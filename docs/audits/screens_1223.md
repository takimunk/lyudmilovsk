# The screens a player opens most: readability and motion, 23 December 2026

Branch `night-ui-1222` (from `review-1222/batch10`). Scope: the diary (to do, things / pockets, map, birds), the shop (every
trader and the counters, `ULyudInventoryUI` / `SLyudShop`; `ULyudCounterTradeSubsystem` opens the same screen), the
restaurant card (`SLyudRestMenu`), the bird guide, the talk panel, the name plates and the town's bubbles. Nothing was run
in Unreal (cloud box); every number below is computed from the sources by two scripts:

* `python3 tools/ui_contrast.py [--all]` (new): WCAG 2 contrast of each text colour on its panel. Colours are read from
  `LyudUIStyle.h` / `LyudDiaryStyle.h` (the few local ones are listed in the script with their file). FLinearColor is
  linear; a translucent panel is blended over the world in sRGB, as Slate does, over the worst world behind it (black for
  dark text, white snow or a lit sky for light text). The paper is `tools/ui_diary_paper.py`'s colour, a little darker for
  its edges and dots. Body text (under 18 pt, 14 pt bold) needs 4.5:1, large 3:1; "secondary" (a label or a date beside
  darker text) 3:1; "inactive" (struck, done) is listed, not marked.
* `python3 tools/ui_text_fit.py --small` (new mode): the DPI scale, the units of height and the pixels of an em at
  1280x720, a phone's 1334x750 and 1920x1080, under the curve in Config and the engine's. The width check
  (`ui_text_fit.py`, ru / en / ja) gained four of these screens' boxes: the shop's keys line, its bought / no-money line,
  its Buy button and the talk panel's "E — next".

## Window sizes and the DPI curve

| | before (no curve in Config: the engine's) | now (`DefaultEngine.ini [/Script/Engine.UserInterfaceSettings]`) |
|---|---|---|
| curve (shortest side) | 480 → 0.444, 720 → 0.666, 1080 → 1.0, 8640 → 8.0 | 480 → 0.5, **720 → 0.75**, 1080 → 1.0, 8640 → 8.0 |
| 1280x720 | scale 0.666, 1080 units tall; 11 pt = 9.8 px, 12 pt = 10.7, 13 pt = 11.5, 14 pt = 12.4 | scale 0.75, 960 units; 11 pt = 11.0 px, 12 = 12.0, 13 = 13.0, 14 = 14.0 |
| 1334x750 (phone) | 0.694, 1081 units; 11 pt = 10.2 px | 0.771, 973 units; 11 pt = 11.3 px |
| 1920x1080 | 1.0 (unchanged) | 1.0 |
| 2560x1440, 4K | 1.333 / 2.0: the same 1080-unit layout, sharper (unchanged: nothing grows out of proportion) | same |

So at 1080p and above nothing changes; below it the UI is 12.6 % bigger than before and has 960 units of height instead
of 1080. What needs height: the shop's list is `ViewHeight - 300` (it measures itself), the diary is 84 % of the window in
pixels (its own scale, not the DPI's), the restaurant card is a scale-to-fit box, the game menu scrolls; the tallest fixed
screens are the transit diagram (~940 with its frame), the book reader (720 + chrome), the photo album (790), the bird guide
and fish book (640 + header and hint, ~800). Nothing in the source positions a piece by a 1080-unit screen height
(searched for 1080: only pixel-based picture code). `ui_text_fit.py --small`: 3 font/screen pairs under 11 px before, 0 now.

Small fonts raised where the scope had them: the name plate's role line 11 → 12, the town bubble's name 10 → 12 (both
measured every paint, so the plate grows with it), the bird guide map's walk times 11 → 12. The restaurant card's 11 pt
lines are drawn ×1.24 by its scale box at 1080p (×1.1 at 720p): ~13.6 / 12 px seen, left. Out of scope and still small:
`Music/SLyudInstrument.cpp` key letters 10-11 pt (fixed key widths).

## Per screen

### Diary (to do, things, map, birds, people, days)

* **Was:** hand sizes 22-50 design units on a spread drawn at 84 % of the window (×0.76 at 1080p: 22 → ~17 pt, 30 → ~23 pt).
  Contrast on the paper: ink 5.56, soft ink 2.95, **pencil 2.52** (descriptions, steps under each quest, counts, a bird's
  Latin name), **faint pencil 1.53** (the map / birds / friends hints, slot names, dates, empty pages, done quests), red
  2.94 (map marks and the followed place), **green 2.14** ("worn", a keepsake given). Motion: takes out, opens, fades in
  0.18 s with the book, out 0.14 s; page turns are drawn; fine, kept.
* **Now:** pencil 4.69, faint pencil 3.33 (large on empty pages, ≥ 3 for labels and dates; done quests are struck), soft
  ink 4.01, red 4.02, green 4.88; ink unchanged. The three hints (map, birds, friends) moved from faint pencil to pencil
  (they are the instructions of their pages). The colours are `LyudDiary::InkSoft / Pencil / PencilFaint / Red / Green`,
  so the 3D book's picture, the map's pencil lines and the hover marks darken with them (a little more graphite; the
  hierarchy ink > pencil > faint stays).
* **Look at on the Mac:** open the diary at 1080p and 720p in ru, en, ja: the faint lines (slot names "голова / руки",
  dates in Days, page numbers) should read without leaning in and still look lighter than the pencil; the to-do list's
  steps under each title; the map's red circle and hint line at the foot; Things' green "worn". If the pencil now looks too
  heavy against the ink, lift `Pencil` toward 0.14 (4.2:1) before touching the faint one.

### Shop / counters (`SLyudShop`)

* **Was:** a 700-unit panel, title 26 bold, rows 19 bold / 14, prices 18, keys line 14 Dim. Contrast all pass (title 10.7,
  row name 8.5, description 7.6, keys 6.2, the faint note 4.57, "buy" he cannot pay 4.36 on the disabled button, the
  red price 4.41 at 18 pt). Motion: fades in 0.18 s rising 12; **popped out** on close.
* **Now:** fades out over 0.14 s, sinking 8 (`SLyudFade::FadeAway`). The screen is the game's again at once: `bShop` is
  false, the lock is off, the pocket's listener gone, the widget lets every click through while it fades and leaves the
  viewport a frame after the fade (from the core ticker, not inside Slate's paint). A second T at once opens a new shop
  over the fading one. World end (`Deinitialize`) still removes it at once. Text fit: keys line 2 lines in every language,
  Buy button and bought line fit.
* **Look at:** open and close with T / Tab / I / Esc and with the pad's B: no flash, the camera turns the very frame after
  the key; buy something and close quickly; at 720p the list is 960 − 300 units tall and scrolls.

### Restaurant card (`SLyudRestMenu`)

* **Was:** a 1180x820 card on the diary paper, scaled to fit; soft-ink notes and pocket line **3.09:1** (11-14 pt), the
  over-budget total **3.03:1**; fades in 0.2 s, **popped out**.
* **Now:** soft ink (0.17, 0.12, 0.08) 4.91:1, warning red (0.45, 0.06, 0.03) 4.57:1; fades in 0.18 s, out 0.14 s in
  place with its shade (no slide: the shade covers the screen). EndPlay removes it at once.
* **Look at:** sit at a table, E for the card, Esc / Tab: the shade and card fade together; the grey notes and the red
  total over budget are clearly readable on the paper in all three languages.

### Bird guide

* **Was:** shade + 700x640 map + 340 list, fades in 0.2 s, **popped out**. Map labels 11-13 pt (walk times 11 italic).
* **Now:** in 0.18 s, out 0.14 s in place (`FadeAway`, zero drop); walk times 12 pt. The world-end path (`bGoing`) still
  removes it at once.
* **Look at:** B to open and close, pad B / View: no pop; at 720p the guide (~800 units) has room in 960.

### Talk panel, name plates, town bubbles (`NpcDialogue.cpp`, `People/TownTalk.cpp`)

* **Was:** the panel 0.8 dark over the world: line 7.7, speaker 6.6, the hero's name 4.37, **"2 / 5" in Faint 3.22** and
  the E key cap **4.33** at 12 pt over snow or a lit sky; name plate role 11 pt at **4.44**; bubble name 10 pt bold. Motion:
  each line fades and rises in 0.16 s, the panel fades out with its last line over 0.22 s, plates and bubbles fade by
  distance and age: fine, kept.
* **Now:** panel 0.88: line 10.1, speaker 8.7, hero's name 5.8, the count in Dim 5.8; the key cap is opaque and a touch
  darker (`LyudUI::KeyCapBrush`, also the use prompt's): 5.55; plate role 12 pt at 0.92: 5.26; bubble name 12 pt (5.17).
  `LyudUI::HudBrush` (the use prompt, hint plate, toasts, quest box) 0.62 → 0.72: body text over a white sky 3.72 → 5.14.
* **Look at:** talk to someone standing against the sky or on snow at noon: the panel a shade darker than before, still
  the world under it; the "2 / 5" now readable; the E cap. The square at noon: role lines under names, bubble names.

## Motion summary

| screen | in | out |
|---|---|---|
| diary | book, then 0.18 s fade (0.22 without the book) | 0.14 s, then the book (0.2 without) |
| shop / counters | 0.18 s, rise 12 | **0.14 s, sink 8 (new)** |
| restaurant card | 0.18 s (was 0.2) | **0.14 s in place (new)** |
| bird guide | 0.18 s (was 0.2) | **0.14 s in place (new)** |
| talk panel | each line 0.16 s, rise 8 | 0.22 s with the last line |
| plates, bubbles | by distance, 0.2 s | by distance, 0.35 s |

`LyudFadeTime::In / Out / Rise / Sink` (`UI/SLyudFade.h`) hold the shared numbers. Every fade is render opacity and a
render transform driven by an active timer that stops when done: no layout, no FText, no per-frame allocation (one small
shared state per close).

## Checks

`tools/ui_contrast.py`: 36 pairs, 0 under the mark (before the change: 12 of the same pairs under it).
`tools/ui_text_fit.py`: 27 widgets, 0 may not fit; `--ja` 0 broken mid-word; `--small` 0 pairs under 11 px (3 before).
`check_unity_names`, `check_console_names`, `check_editor_only`, `check_packaging`, `check_engine_data`, `check_ui_glyphs`,
`check_dead_fades`: clean.

## C++ least sure to compile

* `SLyudFade::FadeAway` (`UI/SLyudFade.h`): `SWidget::RegisterActiveTimer` called on another widget from a static
  member (public in SWidget.h as far as I know), `FWidgetActiveTimerDelegate::CreateLambda` with a non-mutable lambda
  capturing a `TSharedRef` of a function-local struct, `SWidget::GetRenderOpacity`, `SetVisibility(EVisibility)` through
  the `TAttribute` overload, `FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda(...))` with the default
  delay (`Containers/Ticker.h`, now included by the header).
* The three callers capture `TWeakObjectPtr<UGameViewportClient>` and `TWeakPtr<SWidget>` in a `TFunction<void()>` and use
  an if-with-initializer (`if (const TSharedPtr<SWidget> G = ...; V && G.IsValid())`).
* New default arguments: `ULyudInventoryUI::CloseShop(bool bAtOnce = false)` (private, called from the public inline
  `CloseShopForTest`), `ALyudRestaurant::CloseMenu(bool bAtOnce = false)`.

## Open

* The diary's hand sizes (22 the smallest, ~15 px em at 720p in Caveat) were left: raising them is a relayout of every page.
* `LyudUI::Faint` text on the HUD plate (a quest step done) is 2.5:1 over a white sky: inactive, left.
* The 960-unit height at 720p: worth one look at the transit diagram and the book reader, the two tallest fixed screens
  (outside this pass's scope); if one clips, 720 → 0.72 (1000 units) is the next step, not a redesign.
