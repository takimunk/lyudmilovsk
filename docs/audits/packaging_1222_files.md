# Packaging audit, files, paths and cooking: 2026-12-22 (branch `pkg-a-1222`)

This audit covers what works in the editor's `-game` on the Mac and breaks in a cooked, staged package (Mac, Linux,
Windows, iOS, Android) in four areas: loose files read at run time, assets loaded only by a path string, letter case,
and writes. It follows `docs/packaging.md` (the 2026-11-13 and 12-05 audits) and rechecks the tree as it is today. The
other half (editor-only code, fonts, saves, the books and films UI) is in the `pkg-b-1222` audit. Nothing here was
compiled, cooked or run. Paths are relative to `unreal/Lyudmilovsk/Source/Lyudmilovsk` unless they start with `Config/`
or `Content/`.

Severity: **blocker** means the game cannot start or progress. **high** means a feature is silently missing. Then
**medium** and **low**.

## The new check: `tools/check_packaging.py`

```bash
python3 tools/check_packaging.py            # ~1.5 s, stdlib only; exit 1 on a problem
python3 tools/check_packaging.py --strict   # on the cooking machine: per-checkout content must be present too
python3 tools/check_packaging.py -v         # also every path that passed
```

It is a row in `tools/run_all_suites.sh` (`check_packaging`) and item 6 of `docs/testing.md`. It does not replace
`tools/check_package_paths.py`, which walks the disk (~23 s on a full run) and lists every asset an import must make. The
new check is fast and needs no content. It reads `git ls-files` (the case that ships is git's case, not the Mac
disk's), `Source`, `DefaultGame.ini` and `DefaultEngine.ini`. It checks the following:

- **loose**: string literals `"Folder/name.ext"`, `ProjectContentDir() / TEXT("A") / TEXT("b")` and
  `Combine(ProjectContentDir(), ...)` chains, and `LyudSimFiles::ContentDir(TEXT("A"))`. The top folder must be
  staged (NonUFS or UFS). The file must be in git with that exact case (a `%s` pattern must match a file), or be listed
  as per-checkout.
- **assets**: `/Game/` and `/Engine/` literals, `LyudText::LoadTexture(TEXT("F"))` (the `/Game/F/Localized` folder),
  `/Game/` strings in `Content/**/*.json`, the `DefaultEngine.ini` game mode and maps, and the soundscape's
  registry-looked-up pools (`/Game/Audio/<Group>`). Each must be under a `DirectoriesToAlwaysCook` or in `MapsToCook`,
  never under `DirectoriesToNeverCook`, with its folders in git's case.
- **outside**: `ProjectDir() RootDir() EngineDir() EngineContentDir() LaunchDir()` outside `#if WITH_EDITOR`. The
  accepted uses are listed in `KNOWN_OUTSIDE`.
- **writes**: a save, move, delete or `MakeDirectory` whose path comes from `ProjectContentDir()`.
- **case**: an `#include` of the module that resolves only case-insensitively, and backslashes in path literals and in
  json.
- **config**: every staged or cooked folder exists in git with that case. Russian, English and Japanese are complete:
  `Voice/<lang>`, `Inventory/Localized/<lang>`, `strings_<lang>.json` in every `Localization` folder, and
  `lipsync_<lang>.json`. `InternationalizationPreset=All` and `CulturesToStage` hold all three.

Output on the result of this branch:

```
check_packaging: 867 fine (assets 544, config 64, lang 135, loose 108, outside 2, writes 14); 49 asset path(s) not in git
(import-made: tools/check_package_paths.py); 37 notes, 0 problems in 1.4 s
```

The 37 notes are the known exceptions. They are per-checkout content (absent in this cloud checkout), the 11 staged
folders that also hold assets (H1), the 8 sound pools with nothing in git (H2), the two engine-font reads and the head
tracker (`KNOWN_OUTSIDE`), and two loose files nobody reads (L2). Before the config fixes it reported 5 problems: the
game mode (B1), the ICU preset and the three cultures (M1). I tested it by breaking things on purpose, and each break
was reported: a `food/food.json` case slip, an unstaged `Garden`, a write under `Content`, a `/Game/sea/` folder case,
an `m_lyudsea` asset case, an uncooked `/Game/FirstPerson/Anims` asset, a backslash, a `ProjectDir()` read, and a
wrong-case `#include`.

`--strict` here gives 17 problems, all of them content this checkout does not have. On the cooking Mac it must give 0.

## Findings

| # | Sev. | What | Status |
| --- | --- | --- | --- |
| B1 | blocker (if not cooked) | Town game mode named only in config | **fixed** (always cooked) |
| B2 | blocker | `network_built.json` / `railway_built.json` made per checkout, no fallback | not fixed (pipeline); `--strict` gates it |
| B3 | blocker | LFS `.bin` worlds and the hero's import | not fixed (pipeline, known) |
| H1 | high | 11 NonUFS-staged folders also hold 2081 `.uasset` files | not fixed: **verify** |
| H2 | high | 108 town sounds in 8 groups found via the asset registry, none in git | not fixed (import); now listed by the check |
| H3 | high | Books and films are fetched, git-ignored and staged only if present; cinema materials not in git | not fixed (pipeline); `--strict` gates the files |
| H4 | high | 49 other path-loaded assets made by imports (festival audio, diary paper and fonts, North materials, ...) | not fixed (known, `check_package_paths.py`) |
| M1 | medium | ICU data preset was English only; no cultures staged | **fixed** |
| M2 | medium | `World/forest_cover.fcv` made per checkout | not fixed (pipeline); `--strict` |
| M3 | medium | String tables and dev teleports found by listing a NonUFS folder | not fixed: **verify** on Android |
| M4 | medium | Films opened by a full file path from NonUFS; no mp4 player on Linux by default | not fixed: **verify** |
| L1 | low | `lyud.Language` not lower-cased: `EN` finds `strings_en.json` only on the Mac | **fixed** |
| L2 | low | `Audio/sound_points.json`, `FirstPerson/Lvl_FirstPerson.ini` not staged | fine (not read at run time) |
| L3 | low | `Dev` staged in every configuration | left (800 bytes, harmless) |
| L4 | low | `GameFeatureData` scan of `/Game/Unused` (template leftover) | left (known) |
| L5 | low | Engine Slate fonts read by file path | left (fonts: other audit) |

### B1. The town's game mode is named only in config (blocker if the cooker misses it). Fixed.

`Config/DefaultEngine.ini:16` has `GlobalDefaultGameMode=/Game/FirstPerson/Blueprints/BP_FirstPersonGameMode`. The front
end swaps it for `GameModeBase` and puts it back at run time (`docs/startup.md`). No C++ refers to the Blueprint, and
`Lvl_Scene01` is not in git, so nobody can tell whether the map's World Settings name it. The cooker does usually follow
`GameMapsSettings`' soft class paths. But if it does not, the package has no hero, no controller and no camera
manager, and nothing can be played.

Fix: `Config/DefaultGame.ini:87` `+DirectoriesToAlwaysCook=(Path="/Game/FirstPerson/Blueprints")`. That is four
Blueprints (game mode, character, controller, camera manager); their hard references come with them. The check
now fails if a `GameMapsSettings` asset is neither cooked nor a map in `MapsToCook`.

In the package's log, look for: `Failed to find object 'Class /Game/FirstPerson/...'`, or a `DefaultPawn` sphere instead
of the hero.

### B2. The cable car and the railway are built per checkout (blocker). Not fixed.

`Transport/LyudTransport.cpp:237` and `Railway/LyudRailway.cpp:120` (and `Railway/LyudTrainPassenger.cpp:71`) read
`Content/Transport/network_built.json` and `Content/Railway/railway_built.json`. Both files are git-ignored and made by
`tools/transport.py` / `tools/railway.py` (`build_scene01.sh`). The editor makes them when missing (`#if WITH_EDITOR`,
`:238-248` / `:122-131`). A game target logs `Transport: OFF` / `Railway: OFF` (`:252` / `:134`) and goes without them.
Quests that ride the cable car or the train cannot be finished. Both folders are staged, so the fix is only to make the
files before cooking.

Gate: `python3 tools/check_packaging.py --strict` lists them as problems when absent. In the package, look for
`Transport: OFF`, `Railway: OFF`, and `find "$APP" -name '*_built.json'` (must be 2).

### B3. LFS worlds and the hero (blocker, known). Not fixed.

`Content/AnimalsData/animal_world.bin` and `Content/BirdsData/bird_world.bin` are LFS (`*.bin` in `.gitattributes`).
A cooking machine without `git lfs pull` stages pointer files: no animals, no birds, and people without the walk grid.
`Characters/Hero/**` is git-ignored, and its `ConstructorHelpers` find makes the cook fail. Both are in
`docs/packaging.md` ("What a packaging pipeline needs", B2/B3) and unchanged.

### H1. Staged loose-file folders that also hold assets (high, verify). Not fixed.

`DirectoriesToAlwaysStageAsNonUFS` stages a whole folder. Eleven staged folders also hold cooked assets in git: `UI`
50, `Transport` 871, `City` 87, `Food` 54, `Academgorodok` 357, `Bikes` 26, `Diner` 160, `Europa` 127, `Railway` 112,
`Spacecraft` 136, `Topi` 101 (the check prints them as `mixed` notes). If UAT copies their uncooked `.uasset` files
next to the pak/IoStore, the package carries them twice. With IoStore the loader ignores them. With `-pak` and no
IoStore, an asset that was not cooked could be found loose and refused as uncooked.

Nothing here can confirm UAT's behaviour. In the first package run
`find "$APP" -path '*Lyudmilovsk/Content/*' -name '*.uasset' | wc -l`: it must be 0. If it is not, move each folder's
loose data to a data-only folder (for example `Content/Data/<Folder>`) and change the literals. The check then follows
the new paths, because the staging list and the literals are what it compares.

### H2. 108 town sounds are found only through the registry and none is in git (high). Not fixed, now listed.

`Audio/LyudSoundscape.cpp:346` indexes `/Game/Audio` from the asset registry. The pools at `:366-410` (`{ TEXT("City"),
TEXT("air_rifle") }`, ...) are looked up there and are silent when absent. No string literal names them, so
`check_package_paths.py` cannot see them. `/Game/Audio` is always cooked, so whatever is imported on the cooking machine
ships. In git, though, these folders hold nothing:

| `/Game/Audio/...` | sounds | source in the repository |
| --- | --- | --- |
| City | 64 | `audio/sfx/city` |
| Ship | 11 | `audio/sfx/ship` |
| Winter | 11 | `audio/sfx/winter` |
| Fishing | 8 | none (generated from `audio/sounds.json`; no wav in the repo) |
| Diary | 5 | `audio/sfx/diary` |
| North | 4 | `audio/sfx/north` |
| Nature | 3 | none (`tools/nature_sounds.py`) |
| Rounds | 2 | `audio/sfx/rounds` |

A package built from a fresh checkout has a silent town: the interiors' acts, the quest sound, the ship, winter play,
fishing. Fishing and Nature cannot be rebuilt from the repository at all.

The check lists these groups as `import` notes, and as problems with `--strict` when the folder is not on disk. To fix
it, commit the imported `.uasset` files to LFS as the other groups are, or make `unreal/scripts/import_audio.py` a
pipeline step. In the package's log, `Soundscape: N sounds under /Game/Audio` should be the same N as in the Mac editor.

### H3. Books and films: fetched, ignored, staged if present (high). Not fixed.

`Books/LyudBooks.cpp:135,145` reads `Content/Books/books.json` and `Books/<lang>/<id>.txt`. `City/LyudCinema.cpp:129`
plays `Content/Films/<id>.mp4`. Both folders are git-ignored (`.gitignore:92,94`) and filled by
`tools/books/fetch_books.py fetch` and `tools/films/fetch_films.py`. Both are already in
`DirectoriesToAlwaysStageAsNonUFS` (`Config/DefaultGame.ini:34,36`), so they ship when present. Without the fetch on
the cooking machine, the library's classics shelf is empty and the cinema skips to the feature, with only a log line.
`docs/cinema.md:44` adds a manual rule: leave `Content/Films` out of a build shipped to Mexico. Nothing automates that;
a release script has to drop the line or the folder.

The cinema's own materials, `/Game/Cinema/M_FilmScreen` and `M_FilmBeam` (`City/LyudCinema.cpp:43-44`), are not in git
either. `/Game/Cinema` is always cooked, but it is empty in this checkout.

The check gives per-checkout notes for `Books` and `Films`; `--strict` fails on a missing `books.json`. Look for
`Books: no .../books.json` and `Cinema: N films (M fetched into Content/Films)` in the log. M must equal N, except in a
Mexico build, where it must be 0.

### H4. Other assets that only an import makes (high, known). Not fixed.

`python3 tools/check_package_paths.py` (without `--names-only`) lists 69 problems today, up from 63 on 12-05, all
`MISSING`. Among them are 49 path-loaded assets that are not in git, mostly `/Game/Audio/Festival` (31 references),
`/Game/UI/Diary` (paper, ink, `M_DiaryPage`, the `Caveat`/`Yomogi` fonts: 23), `/Game/North/Materials` (fumarole,
river, steam), `/Game/Food/Meshes/SM_Fork|SM_Spoon`, `/Game/Restaurant/{Meshes,Materials,Localized}`, and
`/Game/South/Meshes` (lighthouse lens and beam). Their folders are all always cooked. The gap is the import, as in
`docs/packaging.md` B2.

### M1. ICU data for Russian and Japanese (medium). Fixed.

`InternationalizationPreset` was unset. The default is English, which stages ICU data for English only. The editor
has every culture, so the difference never showed. The UI's line breaking (Japanese has no spaces), case mapping and
collation go through ICU.

Fix: `Config/DefaultGame.ini:90-93`, `InternationalizationPreset=All` and `+CulturesToStage=en|ru|ja`. The cost is
about 30 MB. The game's own words still come from its JSON tables. In the package, check that a long Japanese line in
the diary and in a dialogue wraps where it does in the editor.

### M2. The forest mask is made per checkout (medium). Not fixed.

`Plants/ForestCover.cpp:28` reads `Content/World/forest_cover.fcv`. The file is ignored (`.gitignore:84`) and written
by `tools/forest_cover.py` from `unreal/scripts/import_world.py`. `World` is staged (`Config/DefaultGame.ini:33`). If
it is absent, every forest tree is kept: a different look and more instances than the editor shows. The check gives a
per-checkout note, and `--strict` fails. In the log, look for `no .../forest_cover.fcv: every forest tree is kept`.

### M3. Folders listed at run time (medium; verify on Android). Not fixed.

`LyudText.cpp:103` (`FindFiles` over `Content/Localization/*`, the 41 generated string-table folders) and
`Dev/LyudDev.cpp:142` (`Dev/teleports/*.json`) list NonUFS folders. That works on desktops. On Android, NonUFS files
sit in the OBB, and if listing them fails only the root table loads, so most names, barks and quest texts show keys.
Verify on the first Android package. Moving `Localization` to `DirectoriesToAlwaysStageAsUFS` (the pak's index can
always be listed) is the safe change. The simulations no longer need NonUFS (`docs/packaging.md` F2, M5).

### M4. Films from a full file path (medium on mobile and Linux; verify). Not fixed.

`City/LyudCinema.cpp:129` hands `UFileMediaSource` a `ConvertRelativePathToFull` path into `Content/Films` (NonUFS).
That is fine on Mac and Windows. On iOS and Android the full path is not a real path (`World/LyudSimFiles.h:14`
explains why the sims avoid it), and Android's player must read the mp4 from the OBB. UE's convention is
`Content/Movies`. Linux has no default mp4 player plugin. Verify that a film plays on each platform's first package.
The cinema's behaviour belongs to the films owner (`pkg-b-1222`).

### L1. Language code case (low). Fixed.

`lyud.Language` (`LyudText.cpp:16`) names loose files: `Localization/**/strings_<lang>.json` and
`Dialogue/lipsync_<lang>.json`. `EN`, from an ini, `-ExecCmds` or a hand-edited settings file, finds them on the Mac's
disk but not on Linux, Android or iOS, where every table is empty.

Fix: `LyudText.cpp:251-254`, `InternLanguage` trims and lower-cases the code. Every file in git is lower case.
`tools/check_unity_names.py` and `tools/check_console_names.py` both pass. The one new local (`Trimmed`) shadows
nothing.

### L2-L5

- L2: `Content/Audio/sound_points.json` (written by `tools/sound_points.py`) and `Content/FirstPerson/Lvl_FirstPerson.ini`
  are not staged, and no game code reads them. They stay `unstaged` notes in the check.
- L3: `Dev` (`Config/DefaultGame.ini:25`, the teleport json) ships in every configuration. It is harmless; the dev mode is
  off in Shipping without `-dev`.
- L4: `Config/DefaultGame.ini:6` scans `GameFeatureData` in `/Game/Unused` with the plugin off. This is a template
  leftover, already noted in `docs/packaging.md`.
- L5: `Restaurant/SLyudRestMenu.cpp:45` and `UI/LyudDiaryStyle.cpp:104` read `Engine/Content/Slate/Fonts/Roboto-*.ttf`
  by file path. UAT stages `Engine/Content/Slate` for clients. Fonts belong to the other audit; the check lists both
  in `KNOWN_OUTSIDE`.

## Checked and fine (2026-12-22)

- **Staging**: all 108 run-time reads of loose files under `Content` are in staged folders and in git with exact case
  (6 are per-checkout). That covers the 89 `ProjectContentDir()` uses, `LyudJsonCache::Get`, `LyudJson::ReadContent`, the
  sims' `LyudSimFiles::ContentDir(BirdsData|PeopleData|AnimalsData)`, `UI/` quests, and `Localization/`.
- **Cooking**: all 544 asset references are under a `DirectoriesToAlwaysCook`: path literals, `LoadTexture` folders,
  the 61 `/Game/` strings in `Content/**/*.json` (`City/Hi3D`, `City/Buildings`, `Spacecraft/Music`, `Audio/*`), the
  voice folders `/Game/Voice/<lang>` (932 lines each), and the registry queries (`/Game/Audio`, `/Game/Voice/<lang>`,
  `/Game/Restaurant/Meshes`, `/Game/Characters/Humans/Town`). The registry queries' synchronous scans are skipped in a
  cooked game (`RequiresCookedData()`). None is under `/Game/Dev`.
- **Case**: no mismatch in loose paths, asset folders, assets in git, json asset paths or the module's `#include`
  lines. There are no backslashes. Asset lookups inside pak/IoStore ignore case anyway; loose files do not, and L1 was
  the one way in.
- **Writes**: all 14 write sites go to `ProjectSavedDir()` (photos, notes, dev bookmarks, benchmark, sim dumps) or to a
  path a developer types (`CityKit` export, `ForestFloor` audit). Nothing writes under `Content`.
- **Outside Content**: `tools/railway.py` and `tools/transport.py` run only `#if WITH_EDITOR`. The head tracker's
  `tools/headtracker/build.sh` is Mac-only and not in Shipping. Nothing reads `docs/`, `audio/` or the repository root.
- **Languages**: `Voice/{ru,en,ja}`, `Inventory/Localized/{ru,en,ja}`, `strings_{ru,en,ja}.json` in all 42
  `Localization` folders, and `Dialogue/lipsync_{ru,en,ja}.json` are all present.

## Changed on this branch

- `Config/DefaultGame.ini`: `/Game/FirstPerson/Blueprints` always cooked (B1); `InternationalizationPreset=All`,
  `CulturesToStage` en/ru/ja (M1).
- `Source/Lyudmilovsk/Private/LyudText.cpp`: the language code is trimmed and lower-cased (L1).
- `tools/check_packaging.py` (new), a `check_packaging` row in `tools/run_all_suites.sh`, `docs/testing.md` item 6.
