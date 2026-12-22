# Packaging audit 2026-12-22: interface, text, sound and saves in a cooked build

What behaves differently in a packaged (cooked Development or Shipping) game than in the editor's Play or its `-game`,
in the four areas a player meets first: the interface and its keys, the words and their fonts, the sound, the saves.
Worktree `pkg-b-1222`. Nothing was compiled, cooked or run: every "check in a packaged run" below is for the first
package (docs/packaging.md, "Checklist: the first cooked Mac build", step 6). Staging, cook lists and file-name case
belong to another audit (`Config/DefaultGame.ini`, `tools/check_package_paths.py`) and were not edited here.

`file:line` is relative to `unreal/Lyudmilovsk/Source/Lyudmilovsk/` unless it starts with `docs/`, `tools/` or `unreal/`.

## The new check: `tools/check_editor_only.py`

```bash
python3 tools/check_editor_only.py           # problems, then the reviewed exceptions
python3 tools/check_editor_only.py --quiet   # problems only
```

Python, stdlib only. It walks every `.h`/`.cpp` of the module with comments skipped and the `#if` nesting followed
(`#if WITH_EDITOR`, `WITH_EDITORONLY_DATA`, `&&` with them, the `#else` of `#if !WITH_EDITOR`) and reports:

| Kind | What |
| --- | --- |
| `editor-api` | `GEditor`, `FEditorDelegates`, `UEditor*Library/Subsystem`, asset tools, `FScopedTransaction`, `Get/SetActorLabel`, folders, `PostEditChange*`, property metadata, `MipGenSettings`, `AssetImportData`, `Editor/`/`UnrealEd` includes, outside an editor-only branch |
| `meta-text` | `GetDisplayNameText`, `GetToolTipText`, `GetDisplayValueAsText` outside an editor branch: metadata is not cooked, a package shows the bare enumerator name |
| `pie-only` | a test of `EWorldType::PIE` / `GIsPlayInEditorWorld` without `EWorldType::Game` beside it |
| `engine-file` | a file read by path under `FPaths::EngineContentDir()` |
| `engine-ed` | an `/Engine/Editor*`, `/Engine/VREditor`, `/Engine/EditorResources` asset path |
| `exec` | an engine console command run from game code (not a `lyud.*` one) |

Result on this tree: **688 files, 0 problems, 17 known exceptions** (each listed in the script's `KNOWN` with why it is
fine). A tester for the guard logic was run by hand (nested `#if`, `#else` of `#if !WITH_EDITOR`, comments, strings).

## Findings

| # | Severity | Area | Finding | Fixed |
| --- | --- | --- | --- | --- |
| R1 | medium | keys | Esc during a procedure opened the pause menu | yes |
| R2 | high | fonts | Japanese and the signs ★ ♂ ♀ ✓ ▶ ◀ ↖ ↗ ↘ ↙ ∞ ℃ come only from the engine's fallback fonts | no (verify; plan below) |
| R3 | low | fonts | ₽ on the restaurant card and Vietnamese letters in the diary read engine font files by path | no (verify) |
| R4 | medium | books | without the fetched texts the lending desk showed an empty panel; a loan with no text did nothing | yes |
| R5 | low | films | without the fetched films the cinema already says so and goes on | nothing to fix (verify) |
| R6 | low | settings | the AirPods head-tilt switch was offered in a Mac package, where the helper can never start | yes |
| R7 | low | saves | saves and settings live elsewhere in a package; a first start is in Russian | no (by design; verify paths) |
| R8 | low | world | Topi's wake-up spot is found by its editor label | yes for the next level build (tag) |
| R9 | low | keys | engine keys that a package has and Play has not (F11, Alt+Enter; Development: F1-F5, `;`) | no (note) |
| R10 | low | sound | a package mutes when its window loses focus | no (decision; verify) |
| R11 | low | dev | developer mode in Development packages; `-dev` in Shipping; no console in Shipping | no (by design) |
| R12 | low | view | the hero's 4 cm near plane is set with a console command that may be a cheat | no (verify) |
| R13 | low | mobile | films and books are found as loose files: not on Android/iOS | no (mobile is not close) |

Checked and found the same in a package as in the editor: the menu's other keys (F10, pad Start, B, Android Back),
the game screen and every page that holds the screen (`ULyudInventoryUI::SetExternalScreen`: 22 systems, each read
their Esc after the menu lets it through), the talk box (no Esc of its own; E only), the mouse modes of the menu and
the screens (`SetInputMode(GameAndUI)` with the cursor shown, `DoNotLock`), all `WITH_EDITOR` blocks (actor labels on
helpers, the terrain import, the font import tool, the Python fallbacks of the cable car and the railway), the voice and
sound indexes (`NpcDialogue.cpp:241`, `Audio/LyudSoundscape.cpp:350`: a synchronous registry scan only in an uncooked
`-game`; a cooked registry is complete from the start), the debug overlays (`AddOnScreenDebugMessage`, `DrawDebug*`:
every one behind a `lyud.*.Debug` variable or `ENABLE_DRAW_DEBUG`), every file the game writes (all under
`FPaths::ProjectSavedDir()`: saves, settings, photos `Photo/LyudPhoto.cpp:523`, notes, benchmark), and the console
names (`ECVF_Cheat` nowhere in the game's own variables).

### R1. Esc during a procedure opened the pause menu (medium, fixed)

`LyudGameMenu.cpp:283-345` (`HandleKey`) takes Esc in a package (in Play the editor keeps Esc for itself, `:316`).
It lets Esc through to a page that holds the screen, to the bed (`IsLyingOnThing`, the known fix of a847af84) and to
the ATON start menu. A procedure (pouring, a breath, a sip: `City/SLyudCityProc.cpp`) holds no screen on purpose
(`City/LyudCityThings.cpp:802-806`, its end may open another system's screen that frame), but
`City/LyudCityThings.cpp:3331` (`TickProcedure`) ends it on Esc without a result ("city.proc.walked"). In a package the
menu took that Esc: the game paused over the half-poured glass and Esc never ended a procedure.

Fix: `LyudGameMenu.cpp:335` also returns false while `ULyudCityThings::IsInProc()`. F10 still opens the menu.

Check in a packaged run: start a procedure (a counter's pour, or `lyud.City.Proc` in a Development build), press Esc:
the procedure ends with its "walked off" line and no menu opens; press F10 during one: the menu opens.

### R2. Japanese and signs only through the engine's fallback fonts (high, not fixed)

Every UI font in the game is the engine's default composite font: `UI/LyudUIStyle.h:21-24` (`LyudUI::Font`,
`FCoreStyle::GetDefaultFontStyle`), `AtonOS/AtonStyle.h:28-36` (the hero's computer, also its "Mono" face),
`Plants/PlantDevWidgets.h:18`, `Railway/LyudLevelCrossing.cpp:148`, and the diary's `UI/LyudDiaryStyle.cpp:171` when
its handwriting faces were not imported. That font is Roboto (no kana, no kanji). The engine adds a Japanese face to
it only for the editor's own `ja` culture, and the game never sets a culture (`lyud.Language` is its own variable,
docs/localization.md section 1). So the whole `ja` interface, and these signs in every language, are drawn by
whatever the engine's glyph fallback finds:

| Sign | Keys |
| --- | --- |
| kana, kanji, `℃` | every `ja` string (`℃`: `paper.weather.*`, `music.radio.weather.*`, `ui.aton.wx.*`) |
| ★ | `music.toast.played` |
| ♂ ♀ | `ui.birds.friend_m`, `ui.birds.friend_f` (the diary's hand has them through Yomogi; the default font does not) |
| ✓ | `paper.archive.read` |
| ▶ ◀ | `city.myroom.ui.choose` |
| ↖ ↗ ↘ ↙ | `ui.kite.wind_1/3/5/7` |
| ∞ ≈ | `ui.photo.focus.inf`, `transport.wait.on_call`, `city.ship.count.2` |

In the editor the chain ends in the engine's last-resort font, which lives under `Engine/Content/SlateDebug`; UAT
stages `SlateDebug` for non-Shipping builds only. The localized fallback (`Engine/Content/Slate/Fonts`, a Chinese-style
CJK face) is staged with Slate. So the likely picture: Development looks like the editor; Shipping draws Japanese with
the fallback face's Chinese glyph shapes and shows boxes, or nothing, for any sign the fallback face lacks. This could
not be confirmed here (no engine on this machine).

Check in a packaged run, Development and then Shipping, `lyud.Language ja` (Settings > language): the main menu, the
Settings page, the keys card (H), a toast with ★ (play an instrument), a bird friend's page (♂/♀), the kite's wind
line, the newspaper archive (✓), the hero's room chooser (▶ ◀), the photo focus (∞), the weather on the hero's computer
(℃). Then the same signs in `ru`. Anything drawn as a box or missing confirms this finding.

Proposed fix (not done: it needs an editor import and changes every line's metrics, so `tools/ui_text_fit.py` and the
screens have to be looked at again): give `LyudUI::Font` and `AtonStyle::Font` a project composite font: the engine's
Roboto for Latin and Cyrillic plus a sub-font for kana, kanji, CJK punctuation and the symbol ranges (U+2190-21FF,
U+2200-22FF, U+2500-27BF, U+3000-30FF, U+4E00-9FFF, U+FF00-FFEF) from `fonts/MPLUS1p-Regular.ttf` / `-Bold.ttf`,
imported as `UFontFace` assets under `/Game/UI/Fonts` by `unreal/scripts/import_diary_assets.py` (as the diary's
faces are; `/Game/UI` is always cooked). Measured with fontTools: M PLUS 1p has every sign in the table above, only not
₽ (R3). `ui_text_fit.py` already measures Japanese in M PLUS 1p, so its numbers would become exact.

### R3. ₽ and the diary's Vietnamese letters read engine font files by path (low, not fixed)

`Restaurant/SLyudRestMenu.cpp:34-46` builds a font from `FPaths::EngineContentDir() / "Slate/Fonts/Roboto-Medium.ttf"`
(Roboto Regular and Bold lack ₽; Medium has it). `UI/LyudDiaryStyle.cpp:104` reads `Slate/Fonts/Roboto-Regular.ttf` for
U+1EA0-1EFF in the handwriting. Both are files in the folder `FCoreStyle` itself reads, which is staged with every
Slate game, so they should be there; they are the check's two `engine-file` exceptions. Check in a packaged run (`ru`):
the restaurant card's prices show "₽"; a Vietnamese townsperson's name in the diary (Nguyễn) shows its letters.

### R4. The library without its fetched texts (medium, fixed)

The classics (`Content/Books`, docs/books.md) are fetched per machine by `tools/books/fetch_books.py` and are not in
git: a package built on a machine that never fetched them has none. `Books/LyudBooks.cpp:145-150` then only logs. The
lending desk opened its catalogue with an empty list and no word about it (`Books/SLyudBook.cpp`, `SLyudBookCatalog`);
a loan kept in a save from a machine with the texts, opened from the pocket, did nothing (`Books/LyudBooks.cpp:597`,
`Find` fails: a log line only). The reader itself already said `ui.books.missing` for a text that would not load.

Fix: the catalogue shows a line over its list while the list is empty (`Books/SLyudBook.cpp:662-664, 734-751`):
`ui.books.shelf_empty` at the desk when the whole catalogue is empty ("The classics shelves are empty for now: the
library's books have not arrived yet."), `ui.books.none_found` otherwise (nothing on loan, or no title matches the
search). A loan without its text opens to the toast `ui.books.missing` (`Books/LyudBooks.cpp:598-602`). Two new keys in
`strings_ru/en/ja.json` (the main tables are hand-written; nothing voiced).

Check in a packaged run built without `Content/Books`: the lending desk shows the empty-shelves line; "Read" on the
pocket's book (from an old save) shows the toast. Built with them: the log's `Books: N texts in the catalogue` matches
the checkout's count.

### R5. The cinema without its fetched films (low, nothing to fix)

`City/LyudCinema.cpp:167-186`: a session with none of the day's films in `Content/Films` (fetched by
`tools/films/fetch_films.py`, not in git) toasts `city.film.missing` and goes straight to the feature;
`:423-428` a film that will not open is skipped; `:599-602` a film that does not start in time is skipped; `:321` the
screen without its materials runs as subtitles. The player never sees an empty screen or a stuck session.

Check in a packaged run: a session at the Rassvet with and without `Content/Films`; with them the log says
`Cinema: <film>, N s` (the Mac's media player decodes H.264 in the package: AvfMedia/Electra are engine plugins enabled
by default; **verify** they are in the staged plugin list).

### R6. The head-tilt switch where the helper cannot start (low, fixed)

`Birds/HeadTracker.cpp:64-102`: the AirPods helper is started from `Saved/HeadTracker/LyudHeadTracker.app`, or built
from `../../tools/headtracker/build.sh` (not in Shipping). A package has neither, yet `GameMenu/SLyudGameMenu.cpp`
offered "Head tilt in AirPods steers the bird" on every Mac.

Fix: `FHeadTracker::HelperAvailable()` (`Birds/HeadTracker.cpp:50-64`); the Settings row is built only when it is true
(`GameMenu/SLyudGameMenu.cpp:784-802`); docs/ui.md row list updated. Check in a Mac package: no head-tilt row in
Settings; with the helper copied to `Saved/HeadTracker/` the row is there.

### R7. Where saves and settings go (low, by design)

Saves are `UGameplayStatics::SaveGameToSlot` slots `lyud_save_NNN` plus an index slot (`LyudSave.cpp:131-170`), the
settings are `[Lyudmilovsk.Settings]` in `GameUserSettings.ini` (`UI/LyudSettings.cpp:10-30`). Nothing assumes the
editor's folder or writes next to the project: every write goes through `FPaths::ProjectSavedDir()` or the engine's
save system. In a package that folder is the user's (Mac: `~/Library/Application Support/Epic/Lyudmilovsk/Saved`), so
saves and settings made in the editor are not seen, and a first start has the defaults: **the Russian interface**
(`LyudText.cpp:18`, `lyud.Language` defaults to `ru`; the system language is not looked at) and the main menu at once
(no saves: no front end, `World/LyudFrontEnd.cpp:83`). The map name in a save has the PIE prefix taken off
(`LyudSave.cpp:126`).

Check in a packaged run: save, quit, start again: the front end offers "continue"; the files are in the user folder
above, `Saved/Config/Mac/GameUserSettings.ini` there holds the language; nothing new appears inside the `.app`.

### R8. Topi's wake-up spot by editor label (low, fixed for the next level build)

`Topi/LyudTopiMind.cpp:652-670` looks for the wake-up `APlayerStart` by name or tag, and in the editor also by label;
`unreal/scripts/import_scene01.py` gave it only the label `PlayerStart_WakeUp`. In a package the label does not exist.
Today it does not matter (Scene01 has one `PlayerStart`, and the code falls back to the first), so nothing changes
for a player; the import script now also sets `PlayerStartTag = WakeUp`, so the spot is found in a package when a
second start is ever added. Check: after the next `build_scene01.sh`, `test_topi.py` still wakes him there.

### R9. Engine keys a package has that Play does not (low, note)

`Config/DefaultInput.ini`: `bF11TogglesFullscreen=True` and `bAltEnterTogglesFullscreen=True` act in a package (in Play
F11 is the editor's). The game uses neither key. In a Development package (and `-game`, not Shipping) the engine's
debug bindings stay live: F1 wireframe, F2 unlit, F3 lit, F4, F5 shader complexity, F9 screenshot, `;` the debug camera
(on a Russian layout the key of Ж), `'` the gameplay debugger. Testers of a Development package should know; Shipping
drops them.

### R10. Sound with the window in the background (low, decision)

The editor plays the game's sound whether or not it has focus (an editor preference). A package uses the engine's
`[Audio] UnfocusedVolumeMultiplier` (the engine's default mutes). Nothing in the game's config sets it. Decide whether
the town's sound should go on under another window; if so, add `[Audio] UnfocusedVolumeMultiplier=1.0` to
`DefaultEngine.ini`. Check in a package: switch to another app during a radio programme.

### R11. Developer mode, console and `-ExecCmds` (low, by design)

`Dev/LyudDev.cpp:439-447`: developer mode (F7 panel, teleports, quest jumps, `ui.help.dev` on the keys card) is on in
every non-Shipping build, so a Development package given to a player has it; in Shipping only with `-dev` on the
command line (anyone can add it). Shipping has no console window; the F7 panel's console line runs `GEngine->Exec`
and works there under `-dev`. `UI/LyudSettings.h:8` says `-ExecCmds` overrides a setting for a run: **verify** in
Shipping (the engine reads `-ExecCmds` outside Shipping only, as far as known).

### R12. The hero's near plane (low, verify)

`HeroCharacter.cpp:129-132` runs `r.SetNearClipPlane 4` (the ini's `NearClipPlane` is 5). If the engine registers that
command as a cheat it does not exist in Shipping and the plane stays at 5 cm (a hand or a cup close to the eyes may
clip). Check in Shipping: hold a cup to the face (drinking); compare with Development.

### R13. Films and books as loose files on phones (low)

`City/LyudCinema.cpp:129` hands the media player a full path to `Content/Films/<id>.mp4`; `Books/LyudBooks.cpp:145,
218` checks `Content/Books` with `FPaths::FileExists`. On desktops the staged NonUFS files are plain files; on Android
they sit in the APK/OBB. With R4 and R5 the game says so politely there, but there are no films or books on a phone.

## Staging notes for the owner of `DefaultGame.ini` (not edited here)

- `Books` and `Films` are staged as NonUFS (`DefaultGame.ini:34,36`): right. Both are empty in a build made on a machine
  that never ran the fetch scripts; the cook log cannot tell. A pipeline step `fetch_books.py fetch` / `fetch_films.py`
  (or a check that the folders are non-empty before staging) would catch it.
- The engine's `Slate/Fonts` (R2, R3) must be in the stage: look for `Engine/Content/Slate/Fonts/*.ttf` in the staged
  build (`find "$APP" -path '*Engine/Content/Slate/Fonts*'`). `SlateDebug` is expected only in non-Shipping stages.

## What was run

- `python3 tools/check_editor_only.py`: 688 files, 0 problems, 17 known exceptions.
- `python3 tools/check_unity_names.py`: 0 duplicated names, 0 shadowed variables.
- `python3 tools/check_console_names.py`: 814 console names, 0 duplicated.
- `python3 tools/check_localization.py`: 3 languages, 32886 keys, 11 problems (the known baseline: missing item icon
  pictures).
- `python3 tools/ui_text_fit.py` and `--ja`: 23 widgets, 0 may not fit; 0 Japanese strings broken mid-word (same as
  before the change).
- `python3 tools/check_package_paths.py --names-only`: 500 paths fine, 0 problems.
