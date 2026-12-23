# Interior touch, round 9: the Vaults hall «Своды» and the hero's room (2026-12-22)

Branch `interact-1222-r9b` from `interiors-round5-1222`. Buildings: `shell_chapel_hall` (P-HALL) and `hero_room` (P-HOME).
The round-5 "looks only" pieces a player walks up to, what they did before, what they do now. Data first; the C++ is four
small additions (a lamp flag and branch in the hero's room, two `OnOpen` screen names).

## Audit: the new pieces before this round

| Piece (round 5) | Where | Before | Rank |
|---|---|---|---|
| Green desk lamp | hero_room.py desk (`kit.table_lamp`) | decor; its light went with the door's switch (`LyudHeroRoom.cpp` `ApplyLight`, one `bLight` for both lamps) | 1 |
| His guitar by the bed | `hk.guitar` | decor; the guitar is played only from the diary | 2 |
| Ship's bell on the upper shelf | `hk.upper_shelves` | decor, no thing | 3 |
| His books on the upper shelf | `hk.upper_shelves` | decor, no thing (the room's `shelf_*` places hold items, they don't open books) | 4 |
| Poster column in the foyer | `ck.poster_column` at `_COLUMN` | decor, no thing | 5 |
| Footlights and the stage | `ck.footlights` + its 650 lm lamp | already answer: `stage_switch` (6 m) takes the footlights, the ghost light and the make-up lamp up and down (`LyudCityThings.cpp` `FlipSwitch`); the stage has the audition mark, the piano (open piano), the choir riser; residents: the stage pianist (P-HALL-STAGE), the choir (P-HALL-CHOIR) | met, left |
| Dance parquet | `ck.parquet_herringbone` | already answers: `dance_floor_centre` (hall_dance_night), `dance_steps`, the dance jukebox; residents dance on it (P-HALL-DANCE, town_dances.py) | met, left |
| Proscenium drapes | `ck.soft_curtains` | no moving cloth (a drawn curtain needs a split mesh and a Mac to look at it) | left |
| Suitcase, records on the upper shelf | `hk.upper_shelves` | the room's record player already plays his records (also those on the shelves' places); a suitcase with nothing new to give stays decor | left |
| Orange abazhur | `hk.abazhur` | the door's switch | met (now its own switch alone) |

## What each piece does now

| Piece | Hand | Sound | Visible | Lasting, saved | Residents |
|---|---|---|---|---|---|
| **Desk lamp** (`P-HOME/desk_lamp`, `myroom_desk_lamp`, open `home`) | `TouchThing` (the right hand to the lamp's base, curl 0.45) | `mouse_clicks` at the lamp (imported) | the desk lamp alone goes out or on; note `city.myroom.desk.on/off` | `HeroRoom` `desk` (an older save: as the room's light was) | none: nobody visits the room |
| **His guitar** (`P-HOME/guitar`, `myroom_guitar`, open `guitar`) | the guitar's own hold (`ULyudInstruments::HoldHands`: strumming hand, fretting hand, view eased to -42) after the touch | the synthesised guitar | the instrument screen; without a guitar a toast (two strings left, buy one at Volna Records); hands full: a toast | tunes played and learned (`Instruments` save) | townsfolk within 10 m sway, talk, clap (existing `ULyudInstruments`): the club's hall is behind the wall; no one comes in |
| **Ship's bell** (`P-HOME/ship_bell`, `myroom_bell`) | `TouchThing` (the hand to the bell) | `ship_bell` (3.2 s one-shot, imported) | the page: the first look once, then the watch by the hour with `{time}`, sixteen bells on New Year's night | Maru's basket at night gets a `did: myroom_bell` line (`w:` in the CityThings save); the `once` line is saved | none in the room (the lines hear the hall) |
| **His books** (`P-HOME/home_books`, `myroom_books`, open `books_home`) | `TouchThing`, then the reader's two-handed book hold (`ULyudBookScreen`) | `page_turn` -> `diary_page` | his books on loan: one opens at its bookmark, several his list «Мои книги»; none: a toast | bookmarks and "read" (`Books` save) | none |
| **Poster column** (`P-HALL/bills_column`, `hall_bills`) | `TouchThing` (the hand to the column) | `paper_rustle` -> `diary_pages` | one bill a game day: a first look round once, the Rassvet film, the bird lecture, a faded film, the choir's call for basses, the Friday/Saturday dancing strip, the premiere bill once he has seen it, rain, holidays | the daily cursor and the `once` line (CityThings save) | no resident reads boards (no hook in people's life: `FindFreeThing` is used by nobody for boards); the rain line has people reading it |

## Unexpected player

| Piece × disruption | Result |
|---|---|
| Desk lamp: E twice fast | ok: two toggles (no chooser opens; `Use` refuses only in the frame a choice was taken) |
| Desk lamp: save, load | ok: `desk` saved; `OnGameLoaded` -> `RefreshAll` -> `ApplyLight`; homesim checks the round trip and an older save |
| Desk lamp: new game | ok: `StartOver` lights both |
| Desk lamp / bell / books: seated at the desk | ok: `TouchThing` skips a seated hero; the act runs |
| Desk lamp / bell: holding food, a rod, a bottle | ok: `UHeroReachComponent::Touch` refuses while the hand is taken (the hold stays); the act runs |
| Guitar: no guitar in the pocket | fixed in the same commit: a toast instead of nothing |
| Guitar: hands full (bike led, holding something) | fixed: a toast (`city.myroom.guitar.hands`); `Open` refused silently before |
| Guitar: Esc / Tab / menu / save mid-tune | ok: `ULyudInstruments` closes, the view eases back, the save keeps the view before (docs/instruments.md) |
| Guitar: the item sold or dropped while playing | ok: `Tick` closes when the count is 0 |
| Books: none on loan | fixed: a toast |
| Books: Esc / Tab / walk | ok: the book screen closes itself (`SetExternalScreen`) |
| Bell: E twice | ok: the next watch line (rotate `use`); the `once` line only the first time |
| Bell: at night | ok: the middle watch rung softly; Maru's line asks not to ring at night |
| Column: E twice the same day | ok: a daily act keeps today's line |
| Column: night, the hall shut | ok: `any_hour` (the bills are on a column inside; the foyer is reached only while it is open) |
| Gamepad | ok: every piece is a city thing (the city things' E and its gamepad twin); nothing new is bound |
| Language switch | ok: city prompts and notes are keys rewritten by the city things' prompt |

## Checks run

- `python3 tools/city/interiors.py --check`: check ok (P-HOME 30 things, P-HALL 92).
- `python3 tools/home/home.py --check`: ok (2 lamps, one marked desk).
- `bash tools/homesim/run.sh`: 498 checks, 0 failed (new: one desk lamp, lit apart, saved apart, an older save, a new game).
- `bash tools/citysim/run.sh`: 763 passed, 0 failed.
- `python3 tools/city/quest_audit.py`: 0 errors, 6 warnings (all older: wfair_weekend and others).
- `python3 tools/city/reach_audit.py hero_room`: 0 errors, 0 warnings; `shell_chapel_hall`: 0 errors, 3 older warnings
  (foyer_checkers, lecture_seat, premiere_seat yaws).
- `python3 tools/city/silent_sounds_audit.py --strict`: exit 0 (`ship_bell`, `mouse_clicks` ok; `page_turn`, `paper_rustle`
  alias to imported one-shots).
- `python3 tools/check_unity_names.py`: 0 duplicated names (1 older shadow note, LeafX).
- `python3 tools/check_localization.py`: 11 older problems (item icons), none in these keys; `python3 tools/check_data.py`: 1
  older problem (icons).
- `build_city.py -- hero_room` / `-- shell_chapel_hall` (pip bpy) reproduce the committed exports byte for byte.

## Must be seen in the engine

1. Build: `LyudHeroRoom.cpp/.h`, `HomeModel.h`, `LyudInstruments.cpp` (`OnCityOpen` guitar), `LyudBooks.cpp` (the
   `books_home` lambda branch) are written in the cloud, never compiled.
2. Dev teleport `city.p_home`, evening: E at the green desk lamp: the desk's pool goes out, the abazhur stays; E at the
   door's switch: the abazhur goes; save, load: both as left. `lyud.Home.Report` prints `desk lamp 0|1`.
3. E at the guitar without one: the toast. Developer mode, Instruments, "guitar" (gives one), close, E at the guitar: the
   guitar comes up across him in the room, the view goes down; play a tune; Esc. Check the hand's first touch toward the
   guitar on the floor does not fight the guitar hold.
4. Borrow a book at the library (or `lyud.Books read <id>`), walk home, E at the books on the upper shelf: the reader opens
   at the bookmark; with two books, his list.
5. E at the ship's bell (it sits 1.86 m up on the upper shelf over the low shelves: check the prompt is offered from the
   floor and the hand reaches it): the bell rings once, the first line; again: the watch with the time. At night, Maru's
   basket: the bell line.
6. Dev teleport to P-HALL, the foyer: E at the poster column's foyer face: the hand to the bills, the rustle, today's bill;
   next game day another.
7. Stage: E at `stage_switch` by the stage's east steps in the evening: the footlights, the ghost light and the make-up lamp
   go out together, E again: up (unchanged this round; worth a look with the new footlight strip).
