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
| 1 | Interaction prompt (every "E — ..." line in the world) | A hard-edged black rectangle in the engine's raw style (its own colours and font, not LyudUI's); pops on and off with no fade; the key is not set off from the words. Strings mix "[E] ...", "[E]  ..." (two spaces) and "E — ..." | Planned: rounded HUD panel, the key as a keycap, 0.12 s fade in / out, all "[X] ..." prompts rewritten to the house "X — ..." / ja "X：..." |
| 2 | NPC dialogue panel and name labels | Flat square boxes, ad-hoc colours and fonts (FCoreStyle sizes 11-17 next to LyudUI's), the panel pops in; the name labels are flat boxes; the talk hint duplicated "[E]  Поговорить" | Planned: rounded panels in the LyudUI palette, speaker name in the warm accent, fade-in on every new line, labels on a rounded brush |
| 3 | HUD toasts (top left) | Fade in place, then the stack jumps when one leaves | Planned: slide in from the left while fading; quest toasts get a warm accent bar |
| 4 | Game menu: keyboard and gamepad | Focus went to the whole menu, so arrows, Tab and the d-pad reached nothing: the menu was mouse-only; no visible focus; gamepad B did nothing; option rows needed two separate arrow buttons | Planned: the first item takes focus on every page, a warm focus ring on the focused item, option rows are one focusable row (left/right steps the value), the arrow buttons are mouse-only, B steps back like Esc |
| 5 | Game menu: look | Its own copy of the palette, panel and button styles (LyudMenuStyle) beside LyudUI; pages switch without any motion; the panel pops | Planned: uses LyudUI's styles; panel and every page change fade and rise in |
| 6 | Trader's screen (every shop) | Flat square panel and rows, grey/blue colours from no palette, raw FCoreStyle fonts, hard selection colour, the panel pops | Planned: LyudUI panel, cells (selected cell framed), buttons, fonts and colours, fade-in |
| 7 | Diary (inventory, journal, map, birds) | Gamepad cannot turn pages or put it away | Planned: shoulders and d-pad left/right turn pages, B puts it away |
| 8 | Restaurant card, book reader, city pages, transit screen, bird guide, fish book | All pop in. Their own looks (the printed card, the guide's paper) are deliberate and kept | Planned: where they are built in one place: fade-in wrapper (see the commit list) |
| 9 | Menu settings | Long Russian labels in option rows wrap (AutoWrapText was on the label only); the value column could not wrap in ja | Planned: with #4 (both columns wrap) |
| 10 | Mobile "Меню" button | Engine-default button style, raw font | Planned: LyudUI button and font |
| 11 | Japanese bold | One-weight fallback font: headings in ja are not bolder | Open: import M PLUS 1p as a subfont (Mac) |
| 12 | Diary, bird guide, shop on a gamepad: item selection | The diary's things and the guide's list are mouse-driven | Open (needs a selection model per page; larger than polish) |
| 13 | Other HUD bits (bird flight hints, sailing HUD, photo camera frame, level crossing, fishing) | Mostly LyudUI already; a few FCoreStyle fonts and WhiteBrush squares remain | Open, low visibility |

## What to look at in the engine

See the report on the branch's last commit; the same list is kept here once the fixes are in.
