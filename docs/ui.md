# The game's interface

One game screen, the hero's diary (an A4 planner he takes out of his bag: docs/diary.md), a HUD over the game, and the prompt line for things you can use. All of it is Slate in C++
(`Source/Lyudmilovsk/Private/UI`), every word a key in the string tables (the `localization` skill), ru / en / ja.

## Keys

| Key | What |
|---|---|
| Tab or I | the diary on its things (again: put it away) |
| J | the diary on the to-do list (the quests) |
| M | the diary on the map; on the map the wheel zooms at the cursor, dragging moves it, C finds you |
| K | the diary on the birds: the species met and the befriended birds, with "call" for each friend |
| A / D, arrows, PgUp / PgDn | turn a page (also the tabs on the fore-edge and the dog-eared corners) |
| Esc | puts the diary away (F10 in the editor opens the game menu, which puts it away too) |
| B | the bird guide (when the hero has it, docs/bird_guide.md); B or Esc shuts it |
| L | head lamp on and off (when it is worn) |
| right mouse button, held | binoculars (when they are worn) |
| V | raises and lowers the film camera (when the hero has one); while it is up: the mouse wheel focuses, the left mouse button takes the picture, R rewinds the film |
| P | the photo album |

On a gamepad: View (Back) is Tab, the shoulders turn the diary's pages, Y finds you on the map, B puts the diary away or shuts a
shop or the bird guide; in the game menu (Menu button / F10) the d-pad or the stick moves between items, A presses, left and right
step a row's value or a slider, B goes back a page. The item with keyboard or gamepad focus has a warm ring.

**Leave: Esc = B = Android Back.** Every page, talk and scene that closes on Esc reads one "leave" through
`LyudLeave::Pressed(PC)` / `LyudLeave::IsKey(Key)` (`Private/UI/LyudLeaveKey.h`): the diary, shops, the bird guide, books,
letters, friends, look, garden, kitchen, telescope, instruments, ship poker, cinema, lighthouse, south uses, fish book, hero
room, city pages and choosers, the bed and the sleep chooser, a procedure, a talk, the darkroom and album, the transit
diagram, the ATON start menu, the lab terminal. One press closes or ends the topmost thing only. With nothing up, Esc and
Back open the pause menu and B stays the game's (it puts a drink down). `ULyudGameMenuSubsystem::HandleKey` lets Back through
wherever it lets Esc through (pages, a drink at the lips, a talk, lying, a procedure); B never opens the menu.
`tools/check_engine_data.py` fails on a raw Esc poll.

Inside the diary the arrows and the d-pad (and the left stick, off the map) move a cursor over what can be pressed on the pages:
the first up / down / Enter / A shows it on the chosen thing (or the first), it goes to the nearest button that way, along a list
or the pockets' grid by their order (scrolling it), and left / right turn the page where there is nothing more that way; Enter
or A presses, moving the mouse hides it. It is the menu's warm ring round the thing (`SLyudDiaryScreen::PadMove`, the buttons
register while the live spread is built, `FLyudDiaryPad`). On the map spread the left stick moves the map and the triggers zoom.
In the bird guide up / down (arrows, d-pad, stick) walk the species list and ring that species' birds on the map; the triggers
zoom. There is no device detection: the hints name the keyboard's keys.

## Look

Every screen draws from `Private/UI/LyudUIStyle.h` (palette, panel, cell, button, HUD plate, key cap, focus ring) and
`LyudUI::Font`. Screens come in with `SLyudFade` (`Private/UI/SLyudFade.h`: render opacity and a short rise on an active timer that
stops at rest; no relayout); toasts slide in from the left, the quest box from the right, a new dialogue line or city page fades
in by itself. The interaction prompt draws a leading key ("E — ...", ja "E：...") as a key cap; keys in other words (ЛКМ,
Пробел, 左クリック...) are listed per language in `ui.prompt.key_words`. Money in lines drawn with the UI font is "{0} руб." /
"{0} rub." / "{0}ルーブル": its Roboto faces have no ₽.

**Fonts.** `LyudUI::Font`, `AtonStyle::Font/Mono`, the dev panels and the railway's signs all go through
`LyudFonts::Get(Face, Size)` (`Private/UI/LyudFonts.cpp`): one composite font made in code from the engine's default font
(Roboto: Latin, Cyrillic, Greek, so Russian and English look as before) and M PLUS 1p (`fonts/MPLUS1p-*.ttf`, SIL OFL 1.1,
`fonts/OFL-MPLUS1p.txt`) for kana, kanji, full-width forms and the signs Roboto lacks (★ ♂ ♀ ✓ ▶ ◀ ↖ ─ ≡ ℃), listed between
`LYUD_FONT_RANGES_BEGIN/END`. Before, those came from the engine's last-resort fallback, which a package may not have.
The faces `/Game/UI/Fonts/FF_MPLUS1p_Regular` and `_Bold` are made by `unreal/scripts/import_ui_fonts.py` (no hand work;
`/Game/UI` is always cooked); Bold, Black and Medium faces of the default font map to the Bold face, the rest to Regular.
Without the faces `LyudFonts::Get` is `FCoreStyle::GetDefaultFontStyle`, as before (logged once). Memory: the faces are
held inline, about 1.8 MB each, loaded with the first text drawn; Japanese glyphs then fill Slate's font atlas pages as
they are drawn (as they did with the fallback). The diary keeps its handwriting (`LyudDiaryStyle.cpp`); the restaurant's
card keeps Roboto-Medium for ₽. `python3 tools/check_ui_glyphs.py` checks every character of the ru/en/ja tables and of the
source's `TEXT("…")` literals against these fonts (M PLUS 1p's cmap read from the file; Roboto by a conservative list).

**Japanese line breaks.** Slate (ICU) breaks Japanese between any two characters, so a label in a box that is too narrow
comes out as "目覚 / め" or "Tabまたは / I". Short texts therefore never rely on AutoWrapText in a box sized by its own words
(it takes last frame's width): the HUD's quest box (420 wide) and notes (500) wrap at a fixed width (`WrapTextAt`) and a
title or headline first shrinks a point or two to stay on one line (`LyudHudFit::Fit`); the keys card's key column is
measured to its widest keys and never wraps (keys wider than 178 are not split off); a menu row's label takes 0.62 of the
row in Japanese. No word joiners (U+2060) in the tables: not checked that Slate draws them as nothing. `python3
tools/ui_text_fit.py --ja` wraps the Japanese of these boxes as Slate would and lists every word broken in two (run it after
changing a ja string shown in one of them).

The diary does not pause the game: walking and looking stop and the mouse shows (as the inventory always did). The to-do list and
the map open as a bird too (no hands: the pages just fade in); the things need the hero. Keys are polled, so nothing else loses a key.

## Pages

The diary's spreads, in the order they are in the book (each section's key opens on it; docs/diary.md has the look):

- **Things**: on the left what the hero wears, one row per slot (head, neck, outerwear, body, legs, feet, in the hand); on the
  right what is in the pockets, the chosen thing with its icon, description and what can be done with it (put on / take off, take
  in the hand, drink, eat). The money and the game date are written at the top of the pages.
- **To do**: the quests (current ones, main first, then the finished ones) with the story so far and what to do now (with
  "follow" and "show on the map"). Then the **diary**: every entry by day, oldest first, over as many spreads as it takes (`Screen.Open diary`
  opens its newest spread).
- **Map**: the map drawn in pen and pencil on the paper (`tools/ui_map_ink.py`, from the same world as the painted one at real scale; no words in the picture), the names of the places found (others a faint dot), the quests' next steps circled in red pen (the followed quest's
  twice, pulsing), the player as a red arrow, a scale bar and north. A sticky note: the nearest place and the places found.

## HUD

Top right: the date and time (`UGameCalendar`), the followed quest and its next step. Top left: short notes for a few seconds
(new quest, quest updated or done, new place, an item got): they queue and come up 0.55 s apart with their sound, a quest's note
has its next step under it, quests begun together share a note, the same item again counts up in its note (`SLyudHud::Toast`,
`QuestToast`, `NewQuestToast`, `ItemToast`). Bottom centre: the first-use hints (below). H shows the keys card
(`APlantDevTool`, `SLyudKeysCard`; also the pause menu's "Keys (H)"): reworded at once on a language switch while it is up, the
F7 line only in developer mode. Hidden while the diary, the menu or a trade is open; `lyud.Hud 0`
hides it. Prompts ("[E] ...") go through `ULyudInventoryUI::SetPrompt`, never on-screen debug text.

### First-use hints

Each main key gets one plate, once per game, at the moment it first helps (`ULyudGameScreen::UpdateHints`, table
`LyudFirstHints::HintDefs`), one at a time with 4 s between, never over a talk, the diary, the menu, a trade or another page, a
pause, a seat's cutscene or the camera at the eye (`HintsBusy`). In order of precedence: W A S D / mouse (from the start, until
he walks), E (the first prompt line that offers it), J / Tab (once he has walked), H / Esc (25 s after the diary's hint, so early
in Awakening), M (once a quest's step moves on), Shift / C (outdoors with a bird within 15 m), F / G (the same, feed in the
hand), the right button (binoculars worn, birds within 50 m outdoors), B (the bird guide in the pocket), V (the camera in the
pocket). A hint whose key the player has already used is dropped unseen, and the plate goes as soon as its key is used. The
shown ones go with the save (`HintsShown`, `HintsKept` in the screen's `GameScreen` record): a new game starts with none
shown, a load brings its game's back, and a save from before they were kept (or with no `GameScreen` record) counts as a game
under way with all of them shown. Settings: "Hints: On/Off" (`lyud.Hints`). The birds are looked for once a second
(`UBirdLifeSubsystem::FindBirdsNear`) and only while a bird's hint is still to come.

The plate stands 226 over the screen's foot, and never on what is under it: the use prompt, the talk panel and the
subtitles (Topi's, the radio's, spaceflight's) register as bottom-centre pieces (`LyudHudLayout::AddBottomPiece`, in
`Private/UI/LyudHudLayout.h`) and while one is up the plate stands 26 over the highest (a wrapped prompt, a three-line
subtitle), easing there if it comes up under a plate already shown. Toasts and the quest box are at the top corners and
never meet it. Any new bottom-centre widget registers itself the same way (once, where it is made).

## Settings

The game menu (Esc / F10) has a Settings page on the main and the pause menu: the language (Русский, English, 日本語; every menu
screen is rebuilt at once), four sound volumes (master, surroundings, music, effects; `ULyudSoundscapeSubsystem::SetVolumes`,
applied as the slider moves), the HUD, sun glare, the first-use hints (`lyud.Hints`) and (Mac) AirPods head steering on or off, and under Comfort and Gameplay a few
stepped values: camera motion, full / reduced / off (`lyud.Camera.Motion` 1 / 0.5 / 0: every bob, dip and sway of the view, the
hero's steps, landings and rungs, the skates, the dinghy, the ship and the cabin with it; docs/audits/hero_camera_feel_1222.md),
the sway aboard the motor ship (`lyud.Cruise.Sway`) and the cabin shake in spaceflight (`lyud.Flight.Shake`), the
diary's speed (`lyud.Diary.Speed`), how long the bird's controls stay on screen (`lyud.Bird.HintSeconds`) and help at the dinghy's
helm (`lyud.Sail.Easy`); the page scrolls above its Graphics and Back buttons. They are kept per machine, not per save, in
GameUserSettings.ini (`[Lyudmilovsk.Settings]`, `LyudSettings` in `Private/UI/LyudSettings.cpp`): the language, the toggles and
the stepped values are applied once per run, the volumes into every new world's soundscape. Console: `lyud.Menu
settings|graphics|pause|main|close`, `lyud.Settings.Volume <which> <0..1>`, `lyud.Settings.Language ru|en|ja`; offscreen check
`unreal/scripts/test_settings.py`.

On Settings and Graphics the keys, the d-pad and the stick walk the rows in order (`SLyudGameMenu::OnNavigation`, not Slate's
search of what is on screen): up / down to the next row, each scrolled into sight (the first to the page's top, the last to
its foot), Tab every item, left / right between the language buttons; a volume row takes focus as a whole and left / right
step it by 5 % (the slider inside is for the mouse). `lyud.Menu settings <row>` / `lyud.Menu graphics <row>` opens the page
with that row focused (ringed) and scrolled to, for shots; an unknown id logs the page's ids. Row ids:

* Settings: `language_ru`, `language_en`, `language_ja` (`language`: the current one), `volume_master`, `volume_ambience`,
  `volume_music`, `volume_effects` (`volume`), `hud`, `sun_glare`, `hints`, `head_steer` (Mac only, and only where the AirPods helper can start: not in a package without Saved/HeadTracker), `camera_motion` (`comfort`, `camera`; with PR #180's
  view-motion row: a cycler row with no tag is found by its label's words, `ui.settings.<row>` / `ui.gfx.<row>`; without that
  row the aliases fall back to `ship_sway`), `ship_sway`, `cabin_shake`, `diary_speed` (`play`), `bird_hints`, `sail_help`, `graphics`, `back`.
* Graphics: `preset`, `resolution`, `fps`, `vsync`, `window`, `window_size` (the last two where the platform has them),
  `power`, `motion_blur`, `brightness`, `fov`, `group_view_distance`, `group_shadow`, `group_gi`, `group_reflection`,
  `group_foliage`, `group_effects`, `group_post_process`, `group_texture`, `group_shading`, `group_anti_aliasing`, `back`.

## Quests

How to write a quest (stages, lines by stage, staging in the world, developer commands, a worked example): [quests.md](quests.md).

`Content/UI/quests.json`: a quest is a chain of stages, a stage a few objectives; each objective waits for a game event `Need`
times. A quest begins at a new game (`auto_start`), on an event (`start_on`), or from another quest's reward (`reward.start`);
rewards also give items and roubles. Any system reports events with `ULyudQuests::Notify(this, "event", "target")`:

| Event | Target | Sent by |
|---|---|---|
| `talk` | NPC id (`owner`, `clerk`, ...) | `UNpcDialogueSubsystem::StartTalk` |
| `leave_computer` | | `AAtonComputer` (Leave on the desktop) |
| `reach` | place id from `Content/UI/map.json` | the game screen, from the player's position (on the way in) |
| `get` / `use` | item id (`drink_*` matches by prefix) | `ULyudInventory::Add` / `Remove` (a drink drunk, a handful given) |
| `have` | item id | objective only: counts what is in the pocket |
| `wear` | item id | `ULyudInventory::Wear` / `Equip` |
| `bird` | | the game screen, when the player's pawn stops being the hero |
| `walk` | | the game screen, once per level start, 2.5 m from where the hero stood (the game starts standing) |
| `visit` | plot id (`P-LIBRARY`) | `ULyudCityThings`, the first use of anything in a plot each game day |
| `do` (or an act's own: `read`, `look`, `sit`, `play`...) | the act's target (default the act id) | `ULyudCityThings`, a thing used in a building (docs/city_interiors.md) |
| `photo` | place id from `Content/UI/map.json` | the film camera (`Private/Photo/LyudPhoto.cpp`), when a film is developed and holds a frame taken at that place |

An objective's event may list alternatives (`leave_computer|walk`). An event that a later stage of an active quest waits for
finishes the stages before it, so a teleport, a loaded save or steps done out of order never leave a quest on an old step
(`unreal/scripts/test_quest_flow.py` checks the normal way, a teleport and a load).

Words: `quest.<id>.title|desc`, `quest.<id>.<stage>.log` (the journal entry when the stage begins), `quest.<id>.<objective>.obj`,
`quest.<id>.done`. Places: `place.<id>.name`. Progress, the journal, the places found and the followed quest are saved ("Quests").

The four quests there now (Awakening, Pigeons by the door, Soda, Around here) only use what the game has; they are placeholders,
not story canon (docs/story).

## Equipment

`ELyudItemKind::Wear` items have an `ELyudEquipSlot`; `ULyudInventory::Worn` (saved) holds one per slot, the hand stays
`Equipped`. A new game starts in the clothes from `blender/hero/build_hero.py` (overshirt, hoodie, cargo trousers, sneakers);
the hero's mesh does not change with them yet. The club owner sells a head lamp (40 rub.) and binoculars (60 rub.) at his
window. The head lamp is a spot light following the view; the binoculars zoom the view 5x behind a two-lens mask.

## Files

`Public/UI/LyudQuests.h` (quests, journal, places, map frame), `Public/UI/LyudGameScreen.h` (the screen, the HUD, the lamp and the
binoculars), `Private/UI/SLyudDiary.*`, `LyudDiaryStyle.*`, `Public/UI/LyudDiaryBook.h` (docs/diary.md), `SLyudMapView.*`, `SLyudHud.*`, `LyudUIStyle.h`; `tools/ui_map.py` →
`textures/ui/map_world.jpg`, `textures/ui/binoculars_mask.png`, `Content/UI/map.json`; `unreal/scripts/import_ui_assets.py` →
`/Game/UI/T_WorldMap`, `/Game/UI/T_Binoculars`. After the world map changes: `python3 tools/ui_map.py` and `python3 tools/ui_map_ink.py`, then both imports
(`import_diary_assets.py` for the diary's).

## Checks

`unreal/scripts/test_ui.py` (offscreen `-game` in Lvl_Scene01, see its docstring): quest events, every page in three languages,
the lamp at night, the binoculars, the shop, a save and a load; QUESTTEST / SHOPTEST lines and screenshots. Dev commands:
`Screen.Open inventory|journal|diary|map [place]|none`, `Quest.Event <event> [target] [n]`, `Quest.Start|Advance <id>`,
`Quest.Dump`, `Quest.Reset`, `Inventory.Wear <id>` / `-<slot>`, `Screen.Toast <key>`, `lyud.BinocularsHold 1`.
