# Interior pieces that answer a touch, round 10 (2026-12-23)

Branch `interact-1222-r10c` (from `interact-1222-r9`, #250's head 7057540b). Round 9 made eleven of the interiors' new
pieces answer (the school classroom, the store's sports floor, the Vaults, the hero's room). Today's interior PRs #205,
#220 and #236 added many more that a player walks up to and that did nothing. This round takes the next most inviting
ones in four buildings: the school's entrance hall and canteen, the department store's café, the Rassvet foyer and the
clinic's two doctors' rooms. Everything is data on existing act types (`docs/city_interiors.md`), plus one small C++
change: how the fingers close for the new pieces.

## Audit: what was there and did nothing

| Piece (PR, where) | How often met | Before | Bar points failing | Rank |
|---|---|---|---|---|
| Cake counter with the torte under a dome, under its own lamp (#220, `department_store.py` `_r4`, `st.cake_counter` at 21.2, 7.95) | every visit to the store's café, the brightest thing in it | decor, no thing | 1 prompt, 2 hand, 4 sound, 5 response, 7 save | 1 |
| Plaster bust on a pedestal (#220, `school.py` `_r4`, `sk.plinth_bust` at 2.85, 11.0) | every school visit: in the middle of the entrance hall | decor | all | 2 |
| Two honour boards (#220, `school.py` `_r4`, `ck.honour_board` at ±7.35, 14.65) | every school visit: both hall walls | decor (the gym's older `gym_honours` answers, these did not) | all | 3 |
| Photo screen (#220, `school.py` `_r4`, `sk.photo_screen` at -1.6, 10.6) | every school visit: it breaks the hall's long view | decor | all | 4 |
| Fruit table with the kompot jug between two palms (#220, `school.py` `_r4`, at 25.0, 24.9) | every canteen visit: the middle of the room | decor (the old `canteen_apples` is by the wall) | all | 5 |
| Rassvet's honour board over the lounge (#205, `workers_club.py` looks pass, at 15.7, 12.2) | every Rassvet visit: on the way to the hall's east door | decor | all | 6 |
| Rassvet photo circle's screen (#205, `workers_club.py` `_leap`, at 11.7, 10.0) | every Rassvet visit: between the dance floor and the poster wall | decor | all | 7 |
| The therapist's and the eye doctor's desk lamps, lit (#220, `clinic.py` `_r4`, at c + 0.55, 5.45) | every visit to those doctors, on the desk the hero talks across | decor (the room's switch takes them with the globe) | 1, 2, 4, 5 | 8 |
| Store café's gingham curtains, the Vaults' and the restaurant's drapes | often | decor | (left: a drawn curtain needs a split mesh and an engine to look at it) | - |
| Station halls' centrepiece (#236, `blender/transport/halls.py`) | every station | decor | (left: the halls are the transport's (agent B's) code and halls.json, not city things) | - |
| Restaurant «Янтарь»'s amber column (#236) | the restaurant | decor | (left: the restaurant is its own system, `LyudRestaurant`, not city things) | - |
| Rassvet buffet's cakes under cloches, the clinic's diplomas, the corridor's flowers and magazines | often | decor | (left: the buffet's counter sells already; a diploma says one line) | - |

## What each piece does now

| Piece | Thing (kind, act) | Hand | Sound | Lasting change (saved) | Residents |
|---|---|---|---|---|---|
| **Cake counter** | `P-STORE/f1_cakes` (machine `what=cakes`, `ps_cakes`) | a fingertip on the glass over the torte (curl 0.28, 0.55 s); then the seller on her spot behind it hands the slice across (`ReachToward` + `ULyudHandOff::NpcGives`, the old path of every staffed act that gives) | `rest_plate` | 22 roubles, a pastry, once a day, the seller on shift; Monday Napoleon, Tuesday Medovik, Wednesday Bird's Milk, Thursday Kiev, Friday Prague, Saturday Fairy Tale, each its stamp of `store_tortes` (25 roubles and the Napoleon recipe card when the week is tasted); Sunday and after 20:00 the shut counter's words | shoppers stop before it (`f1_cakes_look`), the seller cuts behind it (`f1_cakes_work`, the `cafe` chore: the café's own work spot is not reached on foot, this one is) |
| **Bust** | `P-SCHOOL/hall_bust` (machine `what=bust`, `school_hall_bust`) | fingertips to the nose (the look point is the nose, 1.75 m), nearly open (0.25), held 0.8 s: the rub | `chalk` (plaster under a finger) | once a day (luck is daily); the first look once; stamp `school_hall/bust`; from then on (Tue-Thu) «the nose seems brighter since you came»; Monday's queue before the algebra test, Friday's thanks, exams (20.05-20.06), rain | pupils stop and look (`hall_bust_stand`, the `look` chore) |
| **Honour boards** | `P-SCHOOL/hall_honours_e` / `_w` (board `topic=honours`, `school_hall_honours_e` / `_w`) | a finger along the lower row of names (0.28) | `diary_page` | a board a day (`rotate daily`), each its first look once; stamp `school_hall/honours`; his own cards: «the school's guest» after five lessons, «young naturalist (hors concours)» with the nature corner, «break-time champion» with three break games, the paper's cutting of his table-tennis cup; September and the last bell | the director goes round them (`rounds` chore) |
| **Photo screen** | `P-SCHOOL/hall_photos` (board `topic=photos`, `school_hall_photos`) | a finger under a print (0.28) | `diary_pages` | a trip a day; first look once; stamp `school_hall/photos`, which completes `school_hall` (15 roubles and the watchman's «old friend» pass); first snow / New Year, the Sea Festival; with three life photographs of his the art teacher asks for one | pupils look (`hall_photos_stand`) |
| **Kompot jug** | `P-SCHOOL/canteen_kompot` (take `item=diner_kompot`, `school_kompot`) | the jug's handle (0.62) | `rest_pour` | a glass of kompot once a school day (an existing item); the first «no fishing for raisins!» once; morning, the long break (two lines), the last of it with the raisins, hot days | pupils drink theirs at the jug (`canteen_kompot_stand`, the `tea` chore: the manner with a cup) |
| **Rassvet honour board** | `P-CLUB2/foyer_honours` (board `topic=honours`, `club_honours`) | a finger to the lower row (0.28) when he stands close under it (the look point 1.9 m); from farther, none (`TouchToward` refuses past arm's length) | `diary_page` | a portrait a day, first look once; his own lines: «the politest partner» with three dance partners, the chess ladder with three wins, «the season's most faithful viewer» with eight films; holidays; shut hours: the club's closed words | the clerk sorts at it (`posters` chore) |
| **Photo circle's screen** | `P-CLUB2/photo_screen` (board `topic=photos`, `club_photo_screen`) | a finger under a print (0.28) | `diary_pages` | a print a day, first look once; Thursday's rehang, first snow; the circle's note when he has five birds photographed, his own sunset pinned «anonymous» with a sky photograph | the clerk (`posters` chore) |
| **Desk lamps** | `P-CLINIC/therapist_lamp`, `P-CLINIC/eye_lamp` (machine `what=switch switch=1`, `clinic_desk_lamp_t` / `_e`, like `light_switch`) | pressed nearly straight (0.12, as every switch) | `mouse_clicks` | the lamp alone off and on (1 m: the room's globe is 2 m up and over); each doctor's first words once; the eye doctor's chart «steps forward» in the dim room; his line after the eye test (`clinic_card/eyes`); the empty evening | the doctors sit at those desks (unchanged) |

Developer teleports (`dev_points`, at the hour after opening unless said): `city.pt.sch_hall` (the bust), `city.pt.sch_kompot`
(12:00), `city.pt.ps_cakes`, `city.pt.rassvet_foyer`, `city.pt.clinic_lamps`.

Files: the four building modules (things and spots only: no geometry, tris and lamps unchanged; every export rebuilt with
pip's bpy and only the things/spots differ), `x_p_school.json`, `x_p_store.json`, `x_p_club2.json`, `x_p_clinic.json` and
their strings, `tools/town/town_rooms.py` (chores) with `rooms_ways.json` (P-SCHOOL, P-STORE, P-CLUB2 recomputed) and
`town_places.json`, the generated `interiors.json`, city strings and dev teleports; C++ only `LyudCityThings.cpp/.h`
(`TouchThing`: the curls and the rub's length).

## The scenes played through (code trace)

* **Torte.** E at the counter (the prompt «E — кусок торта дня» with the price): `Run` -> `ps_cakes` Ok: 22 roubles spent,
  the pastry in the pocket, `rest_plate` at the counter, the HUD's «Торты «Универмага»: 1 из 6», the page with the day's
  torte (3 minutes over 0.6 s, moves held). The hand: the fingertip goes to the glass over the front row (0.25 s in, 0.55 s
  in all). If the seller stands at the counter's back (her chore) she reaches the slice across; `ULyudHandOff` waits while
  his hand is in the touch and his fingers then close on it. E again: «На сегодня хватит». No seller on shift: refused
  with the staff words; under 22 roubles: the money words, nothing counted.
* **Bust.** E: «Потереть нос на удачу», `chalk`, the fingertips at the nose for 0.8 s (moves held 0.6 s of it), the
  page with the first look (once), the stamp. E again the same day: «На сегодня хватит».
* **Honour boards / photo screen.** E: a finger to the lower row (or under a print) for 0.55 s, the paper's sound, the
  day's line (the same however often he reads it that day), the stamp. The third piece of the hall completes
  `school_hall`: the toast, the diary's keepsake, 15 roubles.
* **Kompot.** E at the jug: the handle's grip, the pour, the glass in the pocket (`diner_kompot`), the page; again: refused.
  At night, on Saturday and Sunday the school is shut: the closed words of the school's takes, nothing given.
* **Rassvet.** The board is high: the finger reaches its lower row only from close under it (else no hand), the paper's
  sound, the day's portrait; the screen at hand height: the finger.
  Before 12 and after 23 the club's closed words.
* **Lamps.** E: the switch's press, `mouse_clicks`, `FlipSwitch` (1 m): only the desk lamp goes; the note «Свет выключен»
  and the doctor's words. Walking into another plot gives the lamp back to the building's hours (as every switch).

## The unexpected player

| Piece × disruption | Result |
|---|---|
| all × walk off mid-page | ok: the page closes at 2.5 m; the touch is over (0.55 s; the rub 0.8 s, of which 0.6 s the act's minute holds his moves) |
| cakes/bust/kompot × E twice fast | ok: the second is refused (`daily 1`), nothing paid or given twice (citysim) |
| boards × E twice | ok: a daily board keeps today's line; the once-line is not shown again |
| lamps × E twice fast | ok: off/on, the next line |
| all × Tab/J/M/Esc/gamepad B mid-act | ok: any screen closes the page (the city things' old path); no new leave read was added |
| all × busy hands (a bottle, food, the rod) | ok: `TouchToward` refuses while the hand is taken, the act runs, the carried thing stays; the slice's hand-off waits for a free hand (4 s) and is dropped after |
| all × leading or riding a bike | ok: nothing of the town is offered (`bCalm`) |
| all × seated | ok: `TouchThing` skips a seated hero; the act runs |
| cakes × the seller away / no money | ok: refused with the staff or money words; nothing counted (citysim) |
| cakes × closing time (20:00), Sunday | ok: the counter's own closed words («Торты накрыты на ночь марлей...»), no slice (citysim) |
| school × night, weekend | ok: the school's closed words; no kompot (citysim) |
| Rassvet × morning (before 12) | ok: the club's closed board words (citysim) |
| all × save/load mid-act | ok: `ResetHeroState` ends the page; stamps, once-lines and today's counts are in the save (citysim, a load on the same day keeps the slice eaten) |
| all × gamepad | as every city thing (its E and the gamepad twin); nothing new bound |
| all × language switch | ok: prompts and lines are keys, rewritten by the city things' prompt |

## Checks run

* `python3 tools/city/interiors.py --check`: check ok (4070 things; collections school_hall:3, store_tortes:6); a rerun of
  `tools/city/interiors.py` leaves the tree clean.
* `python3 blender/city/build_city.py -- school,department_store,workers_club,clinic --no-render` (pip bpy 5.3): the exports
  reproduce the committed jsons.
* `bash tools/citysim/run.sh`: 827 passed, 0 failed (new: `tools/citysim/touch10checks.h`; also a Sunday line for the cakes
  after the every-hour check found the gap).
* `python3 tools/town/town_rooms.py --check`: ok (13 rooms, 441 slots); `--ways P-SCHOOL,P-STORE,P-CLUB2` deterministic on a
  rerun; `tools/peoplesim/check_slot_spacing.py`: ok; `bash tools/peoplesim/run.sh test`: all ok.
* `python3 tools/city/reach_audit.py school department_store workers_club clinic`: 1 error, 8 warnings, all older pieces
  (`kit_clock_6`, the hall murals, `class_teacher_talk`, Rassvet's `kit_clock_1`, the clinic's umbrella stand and two
  others), none of the new ones.
* `python3 tools/city/quest_audit.py`: 0 errors (6 old warnings). `python3 tools/city/silent_sounds_audit.py --strict`: exit 0
  (all five sounds used are imported one-shots).
* `python3 tools/check_unity_names.py`: 0 duplicated names. `tools/check_localization.py`, `tools/check_data.py`: only the
  old missing item icons.

## Must be seen in the engine

1. `city.pt.ps_cakes` on a weekday: E at the cake counter: the fingertip must land on the glass over the front tortes (the
   point is 1.05 m over the floor, 0.25 m in from the front), not in the dome; with the seller on her spot behind it the
   slice must pass hand to hand. The page must name the day's torte.
2. `city.pt.sch_hall`: E at the bust from the front: the fingers must reach the nose (1.75 m, the head of a 1.5 x cast)
   and stay 0.8 s; from the side, no arm thrown back (`TouchToward` refuses).
3. The school's two honour boards: the finger to the lower row (1.85 m east, 1.75 m west); the east one's look point was moved
   to y 15.0 to keep 0.3 m off the old concert poster's thing: check that the prompt of one does not hide the other.
4. `city.pt.sch_kompot` at 12:00: E at the jug: the hand to the jug on the far side of the fruit table (the table is 1.1 m;
   from the north side, by the pupils' spot, it is within reach); pupils at lunch stand at the jug with a cup.
5. `city.pt.clinic_lamps`: E at the eye doctor's desk lamp: only that lamp goes out, the room's globe and the chart's own
   light stay; the chart should read brighter.
6. Rassvet's foyer: the clerk stops under the honour board and before the photo screen without walking through the lounge's
   armchair; the board's prompt must come from below it (1.9 m look point).

## Open doubts

* The slice's hand-off happens only while the seller stands at the counter's back (her chore); the café's own work spot was
  never reached on foot (older: `rooms_ways.json` had it at reach 0), so most of the time the slice goes into the pocket
  with no hand-off, like every other staffed purchase away from its counter.
* The bust's rub is a still touch (0.8 s): `UHeroReachComponent::Touch` has no motion; a real rub would need a moving
  touch there (not this round's file).
* A touch's palm stays at its world point if he walks off in its last 0.2 s (every city touch does this; `HeroReachComponent`
  has no cancel).
* `rooms_ways.json`'s Rassvet paths changed beyond the two new spots (the seats' paths take a slightly different line):
  the round-5 foyer geometry had not been walked before; `town_rooms --check` is ok.
* The pastry stands in for a slice of torte (no torte item exists; no new items this round).
