# Interior pieces that answer a touch: the school and the department store (round 9, 2026-12-22)

Branch `interact-1222-r9a` (from `interiors-round5-1222`). Buildings: the school (`blender/city/buildings/school.py`,
P-SCHOOL) and the department store's first floor (`blender/city/buildings/department_store.py`, P-STORE). The round-4/5
look passes added pieces that a player walks up to and that did nothing.

## Audit: what was there and did nothing

| piece (where) | how often met | what it did before | bar points failing | rank |
|---|---|---|---|---|
| classroom aquarium (school.py `_r4`, kit.aquarium at -18.39, 13.1) | every school visit: the classroom is the first room off the hall | nothing: no thing | 1 prompt, 2 hand, 4 sound, 5 response, 7 save | 1 |
| table-tennis table (department_store.py `_r4`, st.pingpong_table at -17.6, 21.95) | every first-floor visit: the front of the sports corner, by the aisle | nothing: no thing | all | 2 |
| tent with the sleeping bag (department_store.py `_r4`, st.tent at -19.3, 24.0) | the same | nothing | all | 3 |
| touring bicycle on the podium (department_store.py `_r4`, kit.bicycle at -16.45, 24.4) | the same; price tag on the podium | nothing (no bicycle item or shop exists: bikes are free to ride) | all | 4 |
| teacher's green lamp, lit (school.py `_r4`, kit.lamp_green at -13.82, 13.16) | every classroom visit, on the desk the hero talks across | nothing | all | 5 |
| stepped flower stand (school.py `_r4`, sk.plant_stand at -17.95, 6.3) | classroom | nothing (the biology room's `bio_plants` already waters) | all | 6 |
| satchels, exercise books on the desks (school.py `_r4`) | classroom | nothing; the desks themselves are `school_desk` lessons | (left: the desks answer) | - |
| ski rack, sledges, ball nets and bin, racket board (department_store.py `_r4`) | sports corner | nothing | (left: the sports counter's talk covers them; no prop to hold) | - |

## What each piece does now

| piece | thing (kind, act) | hand | sound | lasting change (saved) | residents |
|---|---|---|---|---|---|
| classroom aquarium | `class_aquarium` (machine `what=aquarium`, `school_class_fish`) | the hand to the lid, fingers pinched (TouchThing 0.7) | `aquarium_bubbles` -> `swim_bubbles` | once a day (then «На сегодня хватит»); the duty note read once (`once`); stamp `school_nature/fish`; later days «the striped guppy waits at the ring» (`have`), and «honorary naturalist» when the set is whole | pupils' `look` chore at `class_aquarium_stand` |
| flower stand | `class_plants` (craft `what=watering`, `school_class_plants` like `school_water_plants`) | the hand to the can's handle (0.62) | `water_pour` -> `rest_pour` | once a day; stamp `school_nature/plants` (the biology room's stand gives it too); «Thanks, whoever watered!» after | teacher's `water` chore at `class_plants_stand` |
| teacher's lamp | `class_lamp` (machine `what=switch switch=1`, `school_class_lamp` like `light_switch`) | pressed nearly straight (0.12) | `mouse_clicks` | the lamp goes off/on for the visit (only it: 1 m, the ceiling globes are 2 m off), the exercise books under it in turn; the caretaker's note once (`once`); after lessons (14-16) the empty-room line | teacher's `rota` chore at `class_desk_marking` (marks at the desk) |
| table-tennis table | `f1_pingpong` (play `what=table_tennis`, `ps_pingpong`) | a shake-hands bat grip low before him while the rally runs, pushed forward at each of his hits (new: `ULyudCityThings::HoldGameBat`) | `pingpong_ball` on every hit and at the end | rally alone (the seller serves), six in a row wins; stamp `store_sports/pingpong` on a win; a second win's own line (`have`) | shoppers browse to `f1_pingpong_a/_b` (the two ends) |
| bicycle on the podium | `f1_show_bike` (machine `what=bicycle`, `ps_show_bike`) | the hand to the grips (0.62) | `bicycle_bell` -> `lift_ding` | the first grip once; the seller writes him in the order book (no bicycle is sold: none exists as an item); stamp `store_sports/bicycle`; later «you're number fourteen in my book» (`have`) | shoppers at `f1_bike_look`, the seller tidies (`stock`) |
| tent | `f1_tent` (bed, `height` 0.1, `ps_tent`, pose `lie`, 5 min) | none (a lie: he sits at the bag's edge, hidden, the view settles to the pillow) | `sail_climb_in` (+ the bed's `sheets_rustle`) | the view at the pillow looks up into the yellow lining; first time «shoes off» once; stamp `store_sports/tent`; later «the tent was waiting for you» | shoppers at `f1_tent_look`, the seller tidies (`stock`) |

Sets (saved as stamps, shown in the diary's collections, each paid once): `school_nature` «Живой уголок» (fish, plants,
hamster: the old `school_hamster` and `school_water_plants` give their pieces too; 20 roubles and the «Юный натуралист»
badge), `store_sports` «Спорттовары: всё перепробовал» (pingpong, bicycle, tent, and the old exercise bike, barbell and
wall bars; 30 roubles and the department's pennant). Developer teleports `city.pt.sch_nature` (09:00) and
`city.pt.ps_sports` (10:00).

Files: the two building modules (things and spots only, no geometry, tris and lamps unchanged), `x_p_school.json`,
`x_p_store.json` and their strings, `tools/town/town_rooms.py` (the regexes of the two rooms, and `--ways P-...` to work
out only some rooms), the generated `interiors.json`, city strings, dev teleports, `rooms_ways.json`, `town_places.json`;
C++ only in `LyudCityThings.cpp/.h` (the bat grip and three `what` curls).

## The scenes played through (code trace)

* **Fish.** E at the aquarium: `Run` -> act Ok, the stamp's HUD note «Живой уголок: 1 из 3», `TouchThing`: the right hand to
  the lid point 0.55 s, pinched, and back; `swim_bubbles` at the tank; the page shows the duty note; 2 game minutes pass
  over 0.6 s (moves held). E closes the page. E again: «На сегодня хватит» on the prompt line 2.5 s, nothing else. Pupils
  come and stand at the tank between their desks (`look` chore, a few minutes each).
* **Stand.** The same shape: hand to the can's handle, the pour, the page, 4 minutes. The teacher waters it on her chores.
* **Lamp.** E: the hand presses (0.12), `mouse_clicks`, `FlipSwitch`: the lamp (lit by the school's hours) goes out,
  «Свет выключен» note, the page shows the caretaker's note (once), then the exercise books in turn; E again: on. Walking into
  another plot gives the lamp back to the hours. Outside 8-16 (the school shut) the school's closed words, no switch.
* **Table.** E: no touch (a game); `BeginGame`: the panel «Настольный теннис: продавец подаёт», `bGameBat`: the hand
  blends into the grip over 0.25 s; the ball crosses the bar; E in the window: `pingpong_ball`, the bat pushes 16 cm forward
  and back over 0.3 s; six in a row: the result page, the stamp, the minutes. Esc, walking 2.5 m off, Tab/J/M, a load:
  `EndGame(false)`: the panel collapses, `ClearOverrideHold(this)`, the hand back to whatever it carried.
* **Bicycle.** E: the hand to the grips, the bell, the page: the first grip (once), then the seller's order book, the gears,
  the boy who wants the bell; Saturday's fathers; the rain line.
* **Tent.** E: `sail_climb_in`, he sits at the sleeping bag's edge (0.1 m), hidden, the view settles over 1.6 s to the
  pillow eye 22 cm over the bag looking up (85°) into the yellow lining (the store has no window-view things, so `WindowFrom` finds none);
  the page shows the line; 5 minutes pass; he gets up by himself 2.5 s later; W/Space/E get him up at once.

## The unexpected player

| piece × disruption | result |
|---|---|
| all × walk off mid-page | ok: the page closes at 2.5 m; the touch already ended (0.55 s) |
| fish/stand × E twice | ok: the second is refused with «На сегодня хватит» (daily 1), nothing given twice |
| lamp × E twice fast | ok: on/off; the page turns to the next line; `PromptAllows` keeps the slot |
| table × E twice at the start | ok: the game's own E is ignored in its first frame (`GameFrame`) |
| all × Tab/J/M/Esc mid-act | ok: any screen closes the page and ends the game (bat hold cleared in `EndGame`); lying: Esc gets him up |
| all × busy hands (a bottle, food) | ok: the touch is an Offer override over the carried thing, which comes back; the bat (Grip) wins for the game and `ClearOverrideHold(this)` gives the hand back |
| all × leading or riding a bike | ok: nothing of the town is offered (`bCalm`), and `HoldGameBat` skips while `IsHandTaken` |
| all × seated | ok: no touch while seated; the table's game is played standing (no chair) |
| store × closing time (20:00) | a rally that began before 20 plays out; the tent and the bicycle are shut after 20 (citysim: «not after the store shuts») |
| school × night | the school's closed words (the lamp too: it is not switched while the school is shut) |
| all × save/load mid-act | ok: `ResetHeroState` ends the game (bat cleared), the lie and the page; stamps and once-lines are in the save (citysim) |
| all × gamepad | as every city thing (no change here): the rally's hit is polled on E only, as the old games |
| all × language switch | ok: prompts and lines are keys; the game panel rewrites itself (existing) |

## Checks run

* `python3 tools/city/interiors.py --check`: check ok (4055 things; collections school_nature:3, store_sports:6).
* `bash tools/citysim/run.sh`: 778 passed, 0 failed (15 new: `tools/citysim/touch9checks.h`).
* `bash tools/peoplesim/run.sh test`: all ok.
* `python3 tools/town/town_rooms.py --check`: ok (13 rooms, 432 slots); `tools/peoplesim/check_slot_spacing.py`: ok.
* `python3 tools/city/reach_audit.py school department_store`: the store 0 problems; the school's 1 error and 3 warnings
  are old pieces (`kit_clock_6`, the hall murals, `class_teacher_talk`), none of the new ones.
* `python3 tools/city/quest_audit.py`: 0 errors (6 old warnings). `python3 tools/city/silent_sounds_audit.py --strict`: exit 0.
* `python3 tools/check_unity_names.py`: 0 duplicated names (the one shadow, `LeafX`, is old).
* `python3 tools/check_localization.py`, `tools/check_data.py`: only the old missing item icons.

## Must be seen in the engine

1. `city.pt.ps_sports`, E at the table-tennis table: the hand takes a bat's grip low on the right, every hit pushes it
   forward; the grip must read as a hand holding a bat handle (no bat is drawn: there is no prop mesh of one), not a
   fist in the air. Esc mid-rally: the hand drops back at once.
2. The tent: E from the door side (rucksack in front): the view must end inside the tent looking up at the yellow lining,
   not in the floor slab or outside the canvas; getting up must put him outside the tent, not inside its collision box.
3. `city.pt.sch_nature` on a weekday: E at the aquarium: the hand reaches the lid (the point is 1.05 m up, the tank's
   middle); the pinch looks like fingers, not a fist.
4. The teacher's lamp: E switches only the green desk lamp (the two ceiling globes 2 m away stay lit).
5. Shoppers on the first floor stop at the table's ends, by the bicycle and at the tent's door without walking through
   the table, the podium or the guy lines; pupils stand at the class aquarium during breaks.

## Open doubts

* No bat prop exists (`/Game/Characters/Humans/Props`): the rally's grip is a hand on an invisible handle. A small
  `SM_Prop_bat` would let `FLyudHeldProp` draw it.
* The tent's lie uses the hotel's pillow camera (85° up); the canvas is single-sided cards (inner yellow faces); if a
  face is culled from inside the view may show the store's ceiling through it.
* The first-floor developer teleport `city.p_store.2` moved (it goes before the lowest thing of a storey, now the tent).
* Nothing sells a bicycle (bikes are free to ride); the bicycle's "order" is words and a stamp only.
