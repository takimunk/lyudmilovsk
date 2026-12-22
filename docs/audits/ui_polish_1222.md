# UI polish audit, 22 December 2026

Branch `ui-polish-1222` (from main 1659d118). Scope: how the screens look and how they are driven by keyboard and gamepad;
not what the interactives do in the world. Written before the fixes, ranked by how often a player sees the thing; the
status column is filled in as the fixes land (see the commits on the branch).

Notes on the ground rules every finding is checked against:

* **Window sizes.** No DPI curve is set in Config, so UE's default applies: Slate scales by the window's shortest side,
  1080 px = 1.0. Every screen is therefore 1080 units tall; only the width changes (1280x720 and 1920x1080: 1920 wide;
  3440x1440: 2580 wide; 16:10 Mac windows: 1728; iPad 4:3: 1440). A layout that fits 1440 x 1080 fits everywhere;
  very wide windows only push corner-anchored HUD pieces apart. Fixed-width panels (560-780 units) are fine everywhere.
* **Japanese.** `LyudUI::Font` is the engine's default composite (Roboto), whose fallback font has kana and kanji, so no
  tofu; it has one weight, so "Bold" Japanese is the same weight as Regular. The diary uses Yomogi (its own composite,
  LyudDiaryStyle). M PLUS 1p (fonts/, OFL) is in the repo for the train posters and could become the UI's Japanese
  subfont later (needs a font-face import on the Mac: not done here, see "Open").
* **Performance.** Style objects are function-local statics; animation is done with widget render opacity and render
  transforms driven by active timers that stop when done (no per-frame FText, no rebuilds).

## Findings, most visible first

| # | Screen | Finding | Status |
|---|---|---|---|
| 1 | Interaction prompt (every "E — ..." line in the world) | A hard-edged black rectangle in the engine's raw style (its own colours and font, not LyudUI's); pops on and off with no fade; the key is not set off from the words. Strings mix "[E] ...", "[E]  ..." (two spaces) and "E — ..." | Done: rounded HUD panel, the key as a keycap, 0.12 s fade in / out, all "[X] ..." prompts rewritten to the house "X — ..." / ja "X：..." |
| 2 | NPC dialogue panel and name labels | Flat square boxes, ad-hoc colours and fonts (FCoreStyle sizes 11-17 next to LyudUI's), the panel pops in; the name labels are flat boxes; the talk hint duplicated "[E]  Поговорить" | Done: rounded panels in the LyudUI palette, speaker name in the warm accent, fade-in on every new line, labels on a rounded brush |
| 3 | HUD toasts (top left) | Fade in place, then the stack jumps when one leaves | Done: slide in from the left while fading; quest toasts get a warm accent bar |
| 4 | Game menu: keyboard and gamepad | Focus went to the whole menu, so arrows, Tab and the d-pad reached nothing: the menu was mouse-only; no visible focus; gamepad B did nothing; option rows needed two separate arrow buttons | Done: the first item takes focus on every page, a warm focus ring on the focused item, option rows are one focusable row (left/right steps the value), the arrow buttons are mouse-only, B steps back like Esc |
| 5 | Game menu: look | Its own copy of the palette, panel and button styles (LyudMenuStyle) beside LyudUI; pages switch without any motion; the panel pops | Done: uses LyudUI's styles; panel and every page change fade and rise in |
| 6 | Trader's screen (every shop) | Flat square panel and rows, grey/blue colours from no palette, raw FCoreStyle fonts, hard selection colour, the panel pops | Done: LyudUI panel, cells (selected cell framed), buttons, fonts and colours, fade-in |
| 7 | Diary (inventory, journal, map, birds) | Gamepad cannot turn pages or put it away | Done: shoulders and d-pad left/right turn pages, B puts it away |
| 8 | Restaurant card, book reader, city pages, transit screen, bird guide, fish book | All pop in. Their own looks (the printed card, the guide's paper) are deliberate and kept | Done: where they are built in one place: fade-in wrapper (see the commit list) |
| 9 | Menu settings | Long Russian labels in option rows wrap (AutoWrapText was on the label only); the value column could not wrap in ja | Done: with #4 (both columns wrap) |
| 10 | Mobile "Меню" button | Engine-default button style, raw font | Done: LyudUI button and font |
| 10a | HUD quest box | Rebuilt on every quest event even when unchanged; no motion | Done: rebuilt only when its words change, slides in from the right |
| 10b | Bird taming panel, animal name tags | Flat black square, grey text, FCoreStyle fonts; meter words looked up every frame | Done: HUD plate, LyudUI type and colours; words cached per language |
| 10c | Money and key hints in the tables | "{0} ₽" in two lines drawn with Roboto (no ₽ glyph: a box); en "E: ..." and ja "E — ..." / "E:" variants | Done: руб. / ルーブル; every prompt "E — ..." / ja "E：..." (city sources changed with their tables) |
| 11 | Japanese bold | One-weight fallback font: headings in ja are not bolder | Open: import M PLUS 1p as a subfont (Mac) |
| 12 | Diary, bird guide, shop on a gamepad: item selection | The diary's things and the guide's list are mouse-driven | Done in round 2 (R2-1, R2-2) |
| 13 | Other HUD bits (bird flight hints, sailing HUD, photo camera frame, level crossing, fishing) | Mostly LyudUI already; a few FCoreStyle fonts and WhiteBrush squares remain | Open, low visibility |

## What to look at in the engine

Nothing here was compiled (cloud box). On the Mac, check in ru, en and ja (`lyud.Language en|ja`), at 1280x720 and at a wide
window (3440x1440 or the widest the display allows), with mouse and keyboard and with a gamepad:

1. **Interaction prompt** (walk up to anything: a vending machine, a door, the bike, a person): the key cap and the words line
   up on one baseline; the prompt fades in and out with no flash; a long one (the rowing help, the ladder) stays one line up
   to ~1000 units and wraps beyond; ja "左クリック：..." gets a cap.
2. **Dialogue** (talk to anyone): the rounded panel, the speaker bar (warm for them, pale for the hero), each line fades in;
   name plates over heads are rounded with a warm rule under the one in front.
3. **Toasts and quest box** (pick something up, finish a step): toasts slide in from the left without the others jumping,
   the quest box slides in from the right only when its words change.
4. **Game menu** (F10 / Esc / the pad's Menu): with the keyboard only and with the pad only, every page can be walked with
   arrows / Tab / d-pad / stick; the focus ring shows; option rows step with left/right; volume sliders step 5% at a time
   without pressing A first; Enter/A presses; B and Esc step back and focus returns to the item that opened the page; delete
   a save twice and the keys still work. Language buttons switch and keep focus on the page.
5. **Shop** (any trader), **restaurant card**, **book catalogue and reader**, **bird guide**, **fish book**, **route map**,
   **city pages and cinema subtitles**: each fades in once (the restaurant card not again on +/-), the shop's chosen row is
   framed, B closes the shop.
6. **Diary on a pad**: View opens it, shoulders / d-pad turn pages, Y centres the map, B puts it away.

Changes I am least sure compile (APIs used for the first time in this codebase):
`SSlider::SetRequiresControllerLock` and `SetStepSize` (GameMenu/SLyudGameMenu.cpp, LyudSettingsPage::VolumeSlider);
`SWidget::HasAnyUserFocus()` returning `TOptional<EFocusCause>` (LyudMenuFocus::ShowsRing);
`SWidget::SetRenderTransform(TOptional<FSlateRenderTransform>)` and `FSlateRenderTransform(FVector2f)` (UI/SLyudFade.h);
`SBoxPanel::NumSlots()` (UI/SLyudHud.cpp); `STextBlock::WrapTextAt` (LyudInventory.cpp, SLyudPrompt).

## Open

* Japanese bold: import M PLUS 1p (fonts/, OFL) as font faces on the Mac and add it as LyudUI::Font's Japanese subfont.
* (Gamepad selection inside the diary and the guide, the newspaper's "4 ₽": done in round 2.)
* Smaller HUD pieces still on FCoreStyle fonts: bird flight hints (Birds/BirdHud.cpp), photo camera frame, town chat bubbles,
  the animal naming box (Animals/AnimalFriends.cpp).

## Round 2 (branch `ui-polish2-1222`, on top of round 1)

| # | Screen | Finding | Status |
|---|---|---|---|
| R2-1 | Diary pages on keys / a gamepad | Nothing on a page could be chosen without the mouse (pockets, worn things, actions, quests, links, the map's note); the map could not be moved | Done: a cursor (the menu's focus ring + the thing's hover mark) on the live spread's buttons; arrows / d-pad / stick move it by place on the screen, along lists and the pockets' grid by order (scrolled into sight); left / right turn the page past the last thing that way; Enter / A presses and the cursor keeps its place across the rebuild; the mouse hides it. Map: left stick moves, triggers zoom |
| R2-2 | Bird guide | Mouse-only (hover names a bird, wheel zooms); the pad's B did not shut it | Done: up / down walk the species list (focus ring, scrolled into sight), the species' birds ringed on the map; triggers zoom; pad B and View shut it; hint names the arrows and wraps |
| R2-3 | Restaurant card in ja (and en) | The price lines use a composite of the one file Roboto-Medium.ttf (for its ₽): no fallback face, so "ご注文：{0}ルーブル" had nothing to draw kana and kanji with | Done: only ru (the one language with ₽) uses that face; others LyudUI::Font Bold |
| R2-4 | Diary handwriting, ru / en | Checked every string against fonts/Caveat and fonts/Yomogi: ♂ ♀ ★ (birds' friends) and the Vietnamese letters of townsfolk names (U+1EA0-1EFF) had no glyph | Done: Yomogi subfont takes U+2600-26FF; Roboto-Regular.ttf (engine Slate/Fonts) takes U+1EA0-1EFF |
| R2-5 | Town paper | "4 ₽" for the fair ticket (the only ₽ outside the restaurant) | Done: "4 руб." / "4 rub." / "4ルーブル" in tools/paper/strings_src.py, paper.py rerun (clean) |
| R2-6 | Bird flight hint, wing-strength bar, photo album, fish book | Black squares (WhiteBrush), the raw engine font, the engine's NoBorder buttons; album pops page to page; long fish names run under the count | Done: HUD plate and LyudUI type; rounded bar; album on the shared shade, rounded paper, each page fades in, keys wrap; fish rows on LyudUI's flat button and rounded selection, names wrap |
| R2-7 | ja key hints | " · " between keys in the banya, beach, album and reader lines (house style is "・") | Done in their sources (winter_play, city beach, photo, reading), generators rerun |
| R2-8 | Text fit (`tools/ui_text_fit.py`) | 23 fixed-width texts measured for their longest ru / en / ja string | One over (fish names, R2-6); the rest fit with room (closest: bird guide's "в полёте 12" 90/110, taming meter "Доверие" 65/80) |

**Fonts and Japanese (R2-3/4 findings).** LyudUI::Font, AtonStyle::Font/Mono and every HUD piece use the engine's default
composite, whose fallback (Droid Sans Fallback) has kana and kanji: no tofu, one weight. The diary uses its own composites:
ja all Yomogi (only two rare kanji, 繡 and 蠟, are missing, and they are in city texts drawn in the UI font), ru / en Caveat with
Yomogi for arrows, kana, kanji and now symbols, Roboto for Vietnamese. The restaurant's ₽ face had none (fixed). World signs
(rail signs, the level crossing) and the photo counter's Mono use the default composite too. The transit screen's close
button was "✕" (U+2715, not in Roboto): now "×" (U+00D7) on LyudUI's flat button.

**Window sizes (R2 item 4).** Left the DPI curve at the engine's default (no [/Script/Engine.UserInterfaceSettings] in
Config): it scales by the shortest side, linear, 1080 = 1.0, so every landscape window is 1080 units tall and 1280x720 lays out
exactly like 1920x1080 (nothing can clip at 720p that does not at 1080p; type is 2/3 the pixels, the smallest HUD lines at
12-13 pt become ~11 px). A flatter curve at the small end (720 -> 0.75) would make 720p 960 units tall: the transit diagram
(~940 tall), the photo album (790 + shade) and the guide (~800) would just fit, the game menu scrolls, the restaurant card
scales itself; worth trying on the Mac, not changed blind. 3440x1440 is 2580x1080 units: every panel is a fixed width
(560-1280) centred, the prompt wraps at ~1000, toasts 460, dialogue 800; only corner HUD pieces move apart. 4:3 (1440 wide):
the widest fixed panel is the transit screen at ~1390. A portrait window would scale by its width and clip the transit
screen and the diary's tabs (the game is landscape on iOS).

### What to look at in the engine (round 2)

1. **Diary on a pad and on the keyboard** (Tab, then arrows / d-pad): the ring appears on the first up / down / A, moves to the
   nearest thing, walks the pockets' grid by rows and scrolls it, leaves the grid to the actions; A selects a thing and the
   ring stays on it after the page rebuilds; left past the left page turns back; the mouse moving hides the ring. Quests:
   down the list, right to "follow" / "show on the map". Map: stick pans smoothly, triggers zoom, d-pad walks the note.
   In ja and ru (wider buttons), at 1280x720 and 3440x1440.
2. **Bird guide** (B): up / down rings a species row and its birds on the map; pad B closes; mouse move clears.
3. **Restaurant card in ja**: the order, pocket and tab lines show kana and kanji; ru still shows ₽.
4. **Diary in ru**: a bird friend's "♂ самец..." line, a Vietnamese name on the People pages.
5. **Flying as a bird**: the hint plate and the rounded strength bar. **Photo album** (P): pages fade softly. **Fish book**:
   long names wrap.

APIs used for the first time here (least sure): `SWidget::GetTickSpaceGeometry()` with `FGeometry::GetAbsolutePosition()` /
`GetAbsoluteSize()` converted to FVector2D (SLyudDiary.cpp PadMove); `SWidget::GetType()` compared with an FName and
`StaticCastSharedPtr<SScrollBox>` on a parent found by `GetParentWidget()`; `SScrollBox::GetScrollOffset()`;
`APlayerController::GetInputAnalogKeyState(EKeys::Gamepad_LeftX / _RightTriggerAxis)` and `GetMousePosition`;
`FFontData(FString, EFontHinting, EFontLoadingPolicy)` (LyudDiaryStyle.cpp); `SBorder::BorderImage_Lambda`.

## Round 3 (branch `polish3-ui-1222`, on rounds 1 + 2): what a player sees most

Traced from New game to the first minutes: the main menu (front end or over the town) → New game closes it (or opens the
town) → 2 s quiet → the HUD names Awakening → the hero stands in the club (`walk` 2.5 m finishes "Get up and look around")
→ the owner's name plate and "E — talk" → his lines → the club door → the alley → the cable car, where Awakening ends and
four quests begin in the same frame. Then the talks, the town's lines over heads, the diary's pockets, to-do list and map.

| # | Where | Finding | Status |
|---|---|---|---|
| R3-1 | First minutes: keys | Nothing told a new player any key: no hint for walking, the diary, the menu or the keys card (H) | Done: one hint plate at a time, bottom centre with key caps, only on a new game: W A S D / mouse until he walks, then J / M / Tab until the diary opens, ~45 s later H / Esc; never while the diary, a menu, a shop or a talk is up |
| R3-2 | HUD notes at the end of Awakening | Five notes in one frame (done + four begun), four allowed: "Quest done" was pushed off before it was read; five chimes at once | Done: a queue, one note every 0.55 s, the sound with it; quests begun together share one note; over the cap plain notes go first |
| R3-3 | HUD quest notes | "Quest updated: Awakening" said nothing of what to do | Done: the next step under the headline (also under "New quest"); a done quest's bar is green |
| R3-4 | HUD item notes | The same thing picked up five times was five notes | Done: counts up in the note that is up ("+ Rowan berries ×5"); identical words twice stay one note |
| R3-5 | Keys card (H) | Black square, dev-panel font, editor talk first ("F10 ... in the editor Esc stops"), the F7 dev line for everyone | Done: menu panel, keys in their own warm column, fades in; "Esc — game menu (F10 in the editor)"; F7 only in developer mode |
| R3-6 | Words | J was "дневник заданий / journal / 日誌" while the diary's tab says "Дела / To do / やること"; English Awakening lines stiff ("is deleted", "a little town shows"); en fishing line not in "key — action" form; "K: птицы" | Done (all three languages where the line exists) |
| R3-7 | Main menu | Continue gave no hint which game it resumes | Done: the newest save's name, date and time played under it; ja slot lines use a full-width space |
| R3-8 | Talk panel | Vanished on the last line; no sense of how long the talk is; "E — дальше" plain dim text | Done: fades out with its last line (0.22 s); "2 / 5" on the left; E as a key cap; a second tap within 0.25 s does not skip a line unread |
| R3-9 | Name plates over heads | No cap: a crowd was a stack of overlapping plates (a far one's text drawn over a near one's plate); faded only in the last 1.2 m; others' names as bright during a talk; a plate under a bubble that already names them | Done: five nearest at most (target and talker always), a plate that would overlap a nearer one is left out, fade from 2/3 of the range, 40 % during a talk, none under a bubble |
| R3-10 | Town bubbles | Square; two neighbours' bubbles drawn on each other; the person talked to also had a bubble; the one in front of the hero had bubble and plate in the same spot | Done: rounded, stacked when they would overlap, none for the one talked to, lifted over the plate of the one in front |
| R3-11 | Reading time | Talk lines wait for E (voice or not); bubbles 2.2 s + 18 chars/s (ja 9), 2.5-7 s, the answer after 80 % of it: fine, kept | Checked |
| R3-12 | Map | Place names written over each other (dense town at low zoom) | Done: areas first, then places; a name that would cover a written one is left out at that zoom |
| R3-13 | Diary: to do | The list was titles only: the current step only on the right page | Done: each open quest's current step under its name in pencil; done ones struck and faint |
| R3-14 | Diary: things | The chosen thing did not say it is worn / in hand or how many; empty lines took a line of space; with empty pockets both pages said "pockets are empty" | Done: green "worn / in hand", "в карманах: 3", empty lines left out, left page "Whatever I find, I'll write it down here" |

**Open (round 3).** The prompt (bottom 120) and the talk panel (bottom 60, ~140 tall) can be up together if something else
offers E during a talk: not seen in code, check in the engine. Hints name keyboard keys only (no device detection, as before).
A hint "seen" flag per machine (so a second new game is quiet) would go in `LyudSettings`; not done. Town bubbles keep the words
of the language they came up in when it is switched (they live 7 s at most). The map's name culling has no priority for the
followed quest's place (it is circled in red either way).

### What to look at in the engine (round 3)

1. **New game** (Main menu → New game; ru, en, ja; 1280x720 and 3440x1440; keyboard): "New quest: Awakening" with "Get up and
   look around" under it; ~3 s later the W A S D / Mouse plate above the prompt area; it goes when he walks; then J / M / Tab;
   open the diary and it goes; later H / Esc. Press H: the keys card, keys in a column, ja keys split at "：".
2. **End of Awakening** (`Quest.Advance awakening` to the cable car): "Quest done" (green bar), then one "New quests: ..." note,
   half a second apart, each with its chime.
3. **Talk to the owner**: "1 / 3" and the E cap at the panel's foot; double-tap E; the last line fades out. Stand among people
   (the square at noon): five plates at most, none overlapping; a barking person has a bubble and no plate; two talking
   neighbours' bubbles stacked.
4. **Diary**: To do lists steps under titles; Things: a worn item says "надето", berries "в карманах: 5"; Map zoomed out: no
   names on names.
5. **Main menu with saves**: the line under Continue.

APIs used for the first time here: `FSlateRect::DoRectanglesIntersect` (NpcDialogue.cpp, SLyudMapView.cpp);
`SBox::SetContent` with `SNullWidget::NullWidget` (SLyudHud hint); `TArray::Pop(EAllowShrinking::No)` /
`RemoveAt(i, 1, EAllowShrinking::No)`; `UWorld::GetRealTimeSeconds` (talk double tap); `FString::Split(const TCHAR*, ...)`
with " \u2014 " and "\uFF1A"; `SBorder::ColorAndOpacity_Lambda` returning `FLinearColor`.

## Round 4 (branch `voice-gate-1222`): three faults seen on the Mac

| # | Where | Fault | Status |
|---|---|---|---|
| R4-1 | Settings (and Graphics) on keys / a pad | One scroll slot holding the whole page: Slate's navigation found only rows on screen; focus went language, HUD, sun glare, a half-cut row, then stuck on Back; the sliders were skipped; Hints half hidden, Comfort unreachable | Done: explicit order (`SLyudGameMenu::OnNavigation`), each row scrolled into sight (`ScrollDescendantIntoView`, start / end for the first / last), language buttons one row (left / right), a volume row focusable as a whole stepping 5 % (the slider mouse-only); `lyud.Menu settings|graphics <row>` for shots (row ids in docs/ui.md) |
| R4-2 | Japanese in narrow boxes | "Tabまたは / I", "釣り竿を持っ / て" (keys card), "目覚 / め" (quest title) | Done: measured, non-wrapping key column; HUD quest box / notes wrap at a fixed width, titles shrink before they wrap, columns 420 / 500; ja menu labels 0.62 of the row; two ja strings shortened (省電力, 操船補助 最大); `ui_text_fit.py --ja` |
| R4-3 | First-use hint over the use prompt | The W A S D plate and "E — сесть за компьютер" both at the bottom centre | Done: bottom-centre pieces register (`LyudHudLayout`): prompt, talk panel, Topi's / the radio's / spaceflight's subtitles; the plate stands 26 over the highest one up (226 at least) |

What to look at in the engine: (1) Esc → Settings with arrows only and with the pad only: every row reachable down to Back,
the page scrolls with the ring, left / right on a volume row moves its slider, Tab walks too; Graphics the same;
`lyud.Menu settings hints` and `lyud.Menu graphics fov` open with that row ringed and in sight. (2) ja: H (keys card) shows
"TabまたはI" and "釣り竿を持って" on one line each; a new game's "目覚め" in the quest box and its note on one line; Settings'
rows. (3) A new game at the club's computer: the W A S D plate above "E — сесть за компьютер" with a gap; talk to someone,
radio subtitles: no hint on them.

APIs used for the first time here: `SWidget::OnNavigation` override returning `FNavigationReply::Explicit / Stop`,
`FNavigationEvent::GetNavigationType / GetUserIndex`; `SScrollBox::ScrollToStart / ScrollToEnd`; `SSlider::IsFocusable`
argument; `SBox::Padding` bound to a member (`.Padding(this, &SLyudHud::HintPadding)`); `FSlateFontMeasure::Measure(FString,
FSlateFontInfo)` in the keys card and LyudHudFit.
