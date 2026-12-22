# Developer mode

Everything needed to check the game quickly: jump anywhere, play any quest from any step, fill the pockets, become any bird,
change the time and the weather, and run any feature's shortcuts. One panel (F7) and the `Dev.*` console commands do the same
things, so whatever Dima clicks a test script can type.

Code: `Public/Dev/LyudDev.h` (the registry and the API), `Private/Dev/LyudDev.cpp` (teleports, quest jumps, built-in actions,
console commands), `Private/Dev/LyudDevPanel.cpp` (the panel's tabs), `Private/Plants/PlantDevTool.cpp` (the panel itself and the
World tab). Data: `Content/Dev/teleports/*.json`, the `dev` blocks in `Content/UI/quests.json`. Words: `ui.dev.*`, `dev.*` in the
string tables.

## The panel (F7)

F7 (fn+F7 on a Mac keyboard) opens it over the game; the game keeps running and keeps its keyboard. F7 again or "Close" hides it.
H shows the game's keys. F10 is the game menu. F8 is the editor's eject and stays free.

| Tab | What it does |
|---|---|
| World | date, time of day, time speed; the weather (presets, weather types, phenomena, values, Auto); one tree's age and season |
| Teleport | every teleport point by group (map places, the city plan's plots, squares and promenade shops, every feature's file, code points, your bookmarks), with a search box; "Bookmark this spot", "Copy position", "Fly through walls", "Reload". The line under the buttons is where you stand (world cm, map metres) |
| Quests | every quest in quests.json: its state, a button per stage (jumps there, the current one is lit), a ✓ button per objective of the current stage (fires the real game event), "▶ To the end" (plays it through, see `Dev.Quest <quest> play`), "Forget" |
| Town | the festival on now; every festival in festivals.json with "Day" (the calendar to its day) and a button per part (to its start); first snow; the townspeople, searched by name, job or key (30 rows), "Go to" (two metres off, facing them) and "What now" (their state, also logged as `DEV person`) |
| Pocket | money (+100, +1000, to zero), "One of everything", "Pocket as at the start", "Held only"; every item with +1, +10, −, Wear/Hold |
| Birds | every species: Become (on the hero's hand), Fly (in the air), Nearby (one calm bird beside you), Befriend; back to the hero, feed ×20, all species into the bird book |
| Actions | a console line (any command, Enter; the last six to click again), then every registered action by group. Lit buttons are toggles that are on |

Actions → Game → "Debug line on top" keeps one line over the game for screenshots and bug reports: where you stand (as a
`Dev.TpAt` line and map metres), the game date and time, frame time and fps, the tracked quest and its stage.

Developer mode is always there outside Shipping builds. A Shipping build has it only with `-dev` on the command line.

## Console

| Command | |
|---|---|
| `Dev.Tp <id>` | to a teleport point |
| `Dev.TpAt <x> <y> [z] [yaw]` | to a world point in cm, z where the feet go; without z onto the ground |
| `Dev.TpMap <x> <y> [yaw]` | to a map point in metres (docs/world_map.md frame), onto the ground |
| `Dev.TpList [group]` | logs the points (`DEVTP` lines) |
| `Dev.Where` | logs where you stand as a `Dev.TpAt` line plus map metres, and copies it to the clipboard (paste it into a bug report) |
| `Dev.Bookmark [name]`, `Dev.Bookmark remove <name>` | your own points, kept in `Saved/Dev/bookmarks.json` (not in git) |
| `Dev.Quest <quest> <stage id or number>` | jump to a stage |
| `Dev.Quest <quest> done <objective number>` | complete one objective of the current stage by its real event |
| `Dev.Quest <quest> play` | plays the quest to its end by the real events of every objective (`DEV play <quest> done`, or `STUCK at stage <id>` where an objective's event does not count) |
| `Dev.Quest <quest> forget` | the quest as if never begun |
| `Dev.Do <action id>`, `Dev.List` | run an action, list them (`DEVACTION` lines) |
| `Dev.QA quests [id prefix]` | every quest forgotten and played through by its real events (`DEVQA quest <id> done` or `STUCK at <stage>`, then a summary) |
| `Dev.QA teleports [group\|all] [shots] [wait s] [quit]` | visits every teleport point (not bookmarks), waits (2 s), checks the hero is still there and stands on something that blocks his capsule (WorldStatic and WorldDynamic: the town's buildings, ships' decks, code-built floors; the sea by its level): `DEVQA tp <id> ... ok`, `MOVED`, `FELL` (a point with a z: his feet are 2.5 m or more under it, no floor there), `NO GROUND`, `IN THE AIR` (a point with no ground or in the air is looked at three more times, a wait apart, for ground that streams in or cooks late, as Topi's sand); a summary at the end; `shots` takes a screenshot at each, `quit` closes the game after |
| `Dev.Reload` | re-read the teleport files, quests.json and map.json |
| `Dev.Panel open/close/clickkey <key>` | the panel without a mouse (headless tests, `unreal/scripts/test_devpanel.sh`) |

The older per-feature commands stay (`Quest.*`, `Inventory.*`, `Bird.*`, `Birds.*`, `Transport.Goto`, `lyud.Weather.*`, ...); the panel
calls many of them.

## Hooking a feature in (every thread does this)

A feature is not done until it can be reached and tested from developer mode. For anything you add:

1. **A place**: add its teleport points to your own file `Content/Dev/teleports/<feature>.json` (one file per feature, so branches never
   conflict):

   ```json
   {"teleports": [
     {"id": "north_hut", "group": "north", "name": "dev.tp.north_hut", "x": 12.0, "y": 2400.0, "yaw": 180},
     {"id": "library_hall", "group": "interiors", "name": "dev.tp.library_hall", "x": -310.0, "y": 905.0, "z": 120, "yaw": 90},
     {"id": "ural_bank", "group": "topi", "name": "dev.tp.ural_bank", "place": "ural", "yaw": 90, "time": "23:00"}
   ]}
   ```

   `x`, `y`: map metres in the docs/world_map.md frame (X west, Y north, from the club's portal face), the same numbers as
   `Content/UI/map.json`; or `place`: a map.json id. `z`: world cm of the feet (the floor); leave it out outdoors (the point is dropped onto whatever is solid
   below, or onto the sea's surface), give it indoors (else you land on the roof). A given `z` is a hint: you stand on the first solid thing from 1.5 m above it to 20 m below. `yaw`: degrees, 0 looks west (+X), 90 north. `time`:
   sets the clock on arrival (night-only things). `name`: a string key in all three tables; `group` names a `dev.group.<group>` key.
   Places in map.json are listed on their own. `Dev.Where` gives you the numbers of where you stand.

   A point that moves (a station, a bike, an NPC) is registered in code:

   ```cpp
   #include "Dev/LyudDev.h"
   static LyudDev::FAutoTeleport GOrniTp(TEXT("orni_now"), TEXT("ornithologist"), TEXT("dev.tp.orni_now"),
       [](UWorld* W, FTransform& Out) { /* find him; Out = in front of him, facing him */ return true; });
   ```

2. **A quest**: stages need nothing extra to be jumped to. Give a stage a `dev` block in quests.json when a jump straight into it
   would otherwise leave the hero without what that stage expects (ignored by the game itself):

   ```json
   {"id": "lure", "objectives": [...], "dev": {"tp": "orni_far_meadow", "give": {"bird_feed": 10, "bird_feeder": 1}, "time": "06:00",
     "exec": ["lyud.Weather.Preset clear"]}}
   ```

   `give` tops the pocket up to those counts. Anything that needs code (a feeder already standing, a bird already tame) goes in a
   stage setup, run after the block:

   ```cpp
   static LyudDev::FAutoQuestSetup GLure(TEXT("ornithologist"), TEXT("lure"), [](UWorld* W) { ... });
   ```

   A stage finished by asking a staff talk topic whose conditions need stamps gets them in `exec`:
   `lyud.City.Collections stamp <set/piece>` (one) or `grant <set>` (a count). `give` never holds the item of a stage that is
   nothing but `have` (the jump would finish it), and does hold what an earlier stage got that this or a later one checks.
   `tools/check_devdata.py` reports all three.

   Then play the quest once through with the panel: each stage button, each ✓.

3. **A shortcut** (open a shop, start an eruption, light the Ural, skip a wait): an action, a button in the Actions tab and `Dev.Do <id>`:

   ```cpp
   static LyudDev::FAutoAction GErupt(TEXT("north.erupt"), TEXT("north"), TEXT("dev.action.north.erupt"),
       [](UWorld* W) { /* ... */ });
   // a toggle: give its state too, the button lights while it is on
   static LyudDev::FAutoAction GGlow(TEXT("topi.glow"), TEXT("topi"), TEXT("dev.action.topi.glow"),
       [](UWorld* W) { bGlow = !bGlow; }, [](UWorld* W) { return bGlow; });
   ```

   Ids are `<group>.<what>`, lowercase. Put the registrar at file scope in the feature's own .cpp (static registration, like
   `FAutoConsoleCommand`: no init order to mind). Keep the action itself cheap and safe to press twice.

4. **Words**: `dev.tp.<id>`, `dev.action.<id>`, `dev.group.<group>` in `strings_ru/en/ja.json` (localization skill). A missing key
   shows the raw id, which is fine while working but not for merging.

5. **A system with its own controls** (like the weather) can add a whole section; talk to the dev mode's owner first, and keep it in
   its own file like `PlantDevWeather.cpp`.

## Tests

`unreal/scripts/test_devmode.sh` (offscreen, through the UE queue like every run) lists the actions and points, jumps to a few
points, plays the first quest through, fills the pocket, flies, opens every tab with a shot, and fails on a jump that did not land,
a stuck quest or a missing tab (`check_devmode_log.py`). A new quest gets its own line there: `Dev.Quest <quest> play` must end in
`done`.

`tools/check_devdata.py [--strict]` checks the data with no engine (seconds; run it before every push that touches quests.json,
a teleport file, map.json or a string table): every quest objective's event is one the C++ sends, its target exists (map place
with a radius, item, person or dialogue section, festival), every quest/teleport/action word key is in all three tables, rewards
and `dev` blocks name real items, quests and points, ids are unique. Exit 1 on a problem.

`unreal/scripts/test_devqa.sh` (offscreen, long: about `WAIT` seconds a point) runs `Dev.QA quests` and `Dev.QA teleports all`
and fails on a stuck quest or a point that does not land (`check_devqa_log.py`; `GROUP=north` walks one group,
`CHECK_ARGS=--allow-teleport-problems` only lists the bad points). Run it after adding a region or moving the ground.

The older features' shortcuts (cable car stations, the train, fishing, the restaurant and the diner, lightning, snow on the paths)
are in `Private/Dev/LyudDevFeatures.cpp`; they call those features' own console commands.

## Rules

- No new F-keys for debugging: register an action instead. F7 is the panel, F10 the menu, F8 the editor's eject.
- Dev actions never run on their own: nothing in developer mode ticks unless switched on (fly is the only ticker, while flying).
- Everything a dev action changes is ordinary game state (the pocket, the quests, the clock) and gets saved like it would be in play;
  use "Save (Dev)" / "Load the latest" or a fresh game to go back.
- Logs: every action prints a `DEV ...` line (`DEV tp`, `DEV do`, `DEV quest`, `DEV objective`) so test scripts can grep them.
- Tests: `Dev.*` commands work in `-ExecCmds` and in headless runs; prefer them over simulated key presses.
