# Interior pieces that answer a touch, round 11 (2026-12-23)

Branch `interact-1222-r11e` (from `interact-1222-r10`, PR #286). Rounds 9 and 10 made 21 pieces answer in the school, the
store, the Vaults, the hero's room, Rassvet and the clinic. PR #205 (`interiors-round2-1222`, "looks only": no thing, spot or
lamp added) dressed many other buildings with pieces that invite a hand and did nothing. This round takes the ten most
inviting ones in the places a player walks into in the first hours: five promenade units (each trade's piece is in every
unit of that trade: 13 things on the seawall), the library, and two residents' open flats. Everything is data on existing act
types (`docs/city_interiors.md`); the only C++ is `ULyudCityThings::TouchThing`'s finger shapes.

## Audit: what was there and did nothing

| Piece (#205, where) | How often met | Before | Bar points failing | Rank |
|---|---|---|---|---|
| The cake on the café's window sill (`promenade_unit.py` `cafe_window`, `pk.cake_stand` at -0.55, 0.42; W1-U01, U13, U25) | every café visit; the first thing the promenade sees through the glass | decor | 1 prompt, 2 hand, 4 sound, 5 response, 7 save | 1 |
| The samovar on the pasty house's sill (`pasty_window`, `kit.samovar` at -3.4, 0.44; W1-U12, U24: the payphone's unit) | every visit; the window seat's corner | decor | all | 2 |
| The string of bubliki across the bakery window (`bakery_window`, `pk.bublik_garland` -3.9..1.0 at 2.3 m; W1-U07, U19, U31) | every visit; hangs over the door side | decor | all | 3 |
| The library's rolling ladder on the tall stack (`capsule_library.py` `_leap`, `ck.rolling_ladder` at -4.73, 22.3) | every reading-room visit: it parts the west tables from the middle | decor | all | 4 |
| The matryoshka family on the souvenir window's riser (`souvenirs_window`, three `pk.matryoshka` at -3.6..-3.28; W1-U06, U18, U30) | every visit | decor | all | 5 |
| The newspapers on their poles (`capsule_library.py` `_polish`, `ck.news_rack` at 7.3, 4.05) | every library visit: in the periodicals' corner by the door | decor (the paper on the table is a `take`) | all | 6 |
| The island of new books with its «новинки» card (`_leap`, the low island at 0.7..3.7, 21.0) | every reading-room visit, faces the core | decor (the island's shelves are not things) | all | 7 |
| The barber's hood dryer (`barber_window`, `pk.hood_dryer` at -1.4, 5.98; W1-U09, U21) | every visit: the salon corner | decor | all | 8 |
| Agata's seed cabinet on her work table, flat 3-03 (`stacked_boxes.py` `_agata_home`, `h3.seed_cabinet` at -25.3, 28.07) | every visit of the home quest `home_brandt` | decor (the seed packets on the shelf, `ag_packets`, answer; the cabinet in the middle of the room did not) | all | 9 |
| Markych's still life on its little table, flat 1-01 (`pilotis_curve_slab.py` `_flat_studio`, `h2.still_life`) | every visit to the painter's flat | decor (his easel, paints and pictures answer) | all | 10 |
| Holm's model barque (cobogo, P-T1H2) | often | decor | (left: his ship in a bottle `t1h2_ship` and eleven more of his things answer; a second ship would say the same) | - |
| The books unit's cat on the window display, the beer bar's mugs, the fish shop's string of fish, the bakery's karavai | often | decor | (left: the bakery's and the café's cats already purr; the mugs and fish are out of reach behind the riser, above the glass) | - |
| The library's toy box, the librarian's spectacles and cardigan | the children's corner, the desk | decor | (left: the children's corner has its story hour and shelves; the desk things are hers) | - |
| Priya's dress form (unite), the Mansours' dresser (ribbon block), the saucer café's barista corner, the capsule caretaker's mug | the flats, the café | decor | (left: each room's sewing table, desk, bar and kettle already answer; the next round can take them) | - |

## What each piece does now

| Piece | Thing (kind, act) | Hand | Sound | Lasting change (saved) | Residents |
|---|---|---|---|---|---|
| **Window cake** | `promenade_unit/cafe_window_cake` (machine `what=cake_stand`, `r11_cafe_cake`) | fingertips toward the top tier (curl 0.28) | `rest_plate` | 22 roubles (the bar's price for a pastry), a pastry, once a day, the barista on shift; the first «window edge is the best» once; morning and afternoon words (the cake half gone, turned to the glass), Sunday's «Anthill», the hot day's spoon; stamp `prom_touch/cake`; after closing the café's shut words | the barista hands it across when she stands within 2.6 m (`ULyudHandOff::NpcGives`, the old path of every staffed act that gives) |
| **Samovar** | `promenade_unit/pasty_samovar` (machine `what=samovar`, `r11_pasty_samovar`) | the tap's key taken (0.62) | `rest_pour` | 12 roubles (the counter's tea), a glass of tea, twice a day, the seller on shift; the first words once; the holder too hot, the sugar tongs; frost and heat lines; stamp `prom_touch/samovar` | the seller pours; the hand-off as above |
| **Bubliki** | `promenade_unit/bakery_bubliki` (machine `what=bubliki`, `r11_bakery_bubliki`) | a ring taken (0.62) at the string's room end (2.2 m, past the riser: within reach when he stands under it) | `food_wrap` | 15 roubles (the counter's), bubliki, once a day, the seller on shift; the first untying once; warm in the morning, a bow at the knot by the evening, paper twice over in the rain; stamp `prom_touch/bubliki`; shut after 19 | the seller comes round the counter in the words; the hand-off when she is near |
| **Matryoshka** | `promenade_unit/souvenir_matryoshka` (machine `what=matryoshka`, `r11_souvenir_matryoshka`) | the big doll taken by the head over the riser's high step (0.5, held 0.8 s: the twist) | `sail_block_click` (a wooden click) | every E opens the next doll (`rotate use`): red, yellow, green, the last one solid with «Люда, 1974» under it, then put back together; the seller's nod once; stamp `prom_touch/matryoshka` | the seller's words; no staff needed |
| **Hood dryer** | `promenade_unit/barber_dryer` (machine `what=hood_dryer`, `r11_barber_dryer`) | the toggle on the column pressed (0.12, as every switch) | `mouse_clicks` (one-shot; the hum would be a loop: none plays) | the first click and the barber's «Thursdays are perms» once; then the warm air and the hood ticking as it cools; Thursday's lady in curlers, Saturday's queue before the dances, holidays; stamp `prom_touch/dryer`; Monday the shop's shut words | the barbers' words (a customer's seat spot under the hood is exported, see doubts) |
| **Rolling ladder** | `P-LIBRARY/stack_ladder` (craft `what=ladder`, `r11_lib_ladder`) | the rail gripped at hand height (0.62; the books unit's `books_ladder` gets the same grip) | `sail_bump_wood` | each E the next of the top shelf's finds (bound «Вокруг света», the 1951 pilot with a tram ticket, the encyclopaedia's missing volume «at Markych's», the view over the room); the librarian's «only to the third rung» once; stamp `lib_corners/ladder` | the librarian shelves there (`shelve` chore at `stack_ladder_stand`), readers stand at it |
| **New books** | `P-LIBRARY/new_books` (shelf `topic=new_books`, `r11_lib_new`) | a finger along the covers (0.28) | `diary_page` | a book a day (`rotate daily`): a customs-house detective, «The Baltic Kitchen Garden» signed out by «S. Pham» (Solveig of 3-03), local poems, the coast's birds; Thursday's parcels in brown paper (the librarian's Thursday of `tch_lib_knock`); stamp `lib_corners/new` | the librarian (`shelve` at `new_books_stand`), readers stand |
| **Papers on poles** | `P-LIBRARY/news_poles` (board `topic=newspapers`, `r11_lib_papers`) | the pole taken (0.62) | `diary_pages` | the day's paper (the herring quota, the cable car's holiday timetable, the lighthouse's hundred years, the chess study), the poles' first look once, the rain's queue; stamp `lib_corners/papers`, which completes «Уголки библиотеки» (15 roubles, a typed bookmark) | readers stand at `news_poles_stand` |
| **Seed cabinet** | `P-T3H2/ag_seed_cabinet` (machine `what=seed_drawer`, `r11_t3_seeds`) | the drawer's brass pull pinched (0.7) | `diary_pages` (the packets) | a packet of dill seeds once a day, any hour (her flat is open); Agata's typed labels and her note «for the neighbours: take one each», Solveig's «the rule still stands» once; then the season's drawer (spring nearly empty, summer's «Pink Heart» seed from the roof, autumn's sunflowers drying, winter full) | Solveig in the words (her notes; she is not drawn in her flat: flats are shells), the roof garden the quest `home_brandt` sends him to |
| **Still life** | `P-T4H1/flat_still_life` (board `topic=still_life`, `r11_t4_still_life`) | fingertips to the apple (0.28) | `rest_clink` (the jug touched) | the apple nudged, put back, the chalk rings on the cloth once; then a line a day: the warm lemon, an apple eaten (its core by the easel), folds laid like waves (he paints it like the sea); in the evening the work lamp's shadows | Markych (`okada_easel`'s painter) in the words |

Sets (stamps in the save, the diary's collections, each paid once): `prom_touch` «Набережная на ощупь» (cake, samovar, bubliki,
matryoshka, dryer: 20 roubles and a paper boat folded from the café's menu), `lib_corners` «Уголки библиотеки» (ladder, new,
papers: 15 roubles and a bookmark with his name typed on it). Developer teleports: `city.pt.r11_samovar` (W1-U12),
`city.pt.r11_dryer` (W1-U09), `city.pt.r11_library` (the ladder), `city.pt.r11_seeds` (17:00), `city.pt.r11_still` (11:00).

Files: `promenade_unit.py`, `capsule_library.py`, `stacked_boxes.py`, `pilotis_curve_slab.py` (things and spots only: no
geometry, tris and lamps unchanged; every export rebuilt with pip's bpy, only things/spots differ), `tools/city/content/
x_touch_r11.json` and `strings/x_touch_r11.json` (new files, nothing else's content touched), `tools/town/town_rooms.py`
(P-LIBRARY's `shelve` chore) with `rooms_ways.json` (P-LIBRARY recomputed) and `town_places.json`, the generated
`interiors.json`, city strings and dev teleports; C++ only `LyudCityThings.cpp` (`TouchThing`'s curls).

## The scenes played through (code trace)

* **Window cake.** E at the café's sill: the prompt «E — кусок торта с витрины» with the price; `Run` -> Ok: 22 roubles, the
  pastry in the pocket, `rest_plate` at the window, the HUD's «Набережная на ощупь: 1 из 5», the page (3 minutes over 0.6 s,
  moves held). `TouchThing`: the fingertips go out over the sill to the top tier (0.55 s) and back. If the barista stands
  within 2.6 m she reaches across (the hand-off waits while his hand is in the touch). E again: «На сегодня хватит». No
  barista on shift: the staff words; under 22 roubles: the money words, nothing counted.
* **Samovar.** The same shape; the hand on the tap key; the second glass the same day runs, the third is refused.
* **Bubliki.** He stands under the string's end (x 0.7, past the riser); the hand goes up to a ring (0.78 m from the
  shoulder, inside `TouchToward`'s 0.94); from farther or from behind the riser no hand (it refuses), the act still runs.
* **Matryoshka.** E: the hand goes over the riser's high step to the big doll's head and holds 0.8 s; the wooden click; the
  page names the doll inside; E again the next one, five steps, round again without the seller's nod.
* **Hood dryer.** E: the toggle pressed (0.12), `mouse_clicks`, the page; nothing loops (no hum is played).
* **Ladder / new books / papers.** E: the hand to the rail, the covers or the pole; the wood's knock or the page's sound;
  2-10 minutes over 0.6 s. The third corner completes the set: the toast, the diary's keepsake, 15 roubles.
* **Seeds.** E at Agata's table, any hour: the pull pinched, the paper of the packets, the packet of dill in the pocket, the
  note (once) or the season's drawer. Again the same day: «На сегодня хватит».
* **Still life.** E: fingertips to the apple, the clink, the first look (once), then the day's line.

## The unexpected player

| Piece × disruption | Result |
|---|---|
| all × walk off mid-page | ok: the page closes at 2.5 m; the touch is over in 0.55 s (the doll's 0.8 s, of which the act's minutes hold his moves 0.6 s) |
| cake/bubliki/seeds × E twice fast | ok: the second is refused (`daily 1`), nothing paid or given twice (citysim) |
| samovar × E three times | ok: two glasses, the third refused; a load the same day keeps the count (citysim) |
| matryoshka/ladder × E many times | ok: each E the next line (`rotate use`), the stamp once; the minutes pass each time (2-3) |
| new books/papers/still life × E twice | ok: a daily line keeps today's words |
| all × Tab/J/M/Esc/gamepad B mid-act | ok: any screen closes the page (the city things' old path); no new leave read was added |
| all × busy hands (a bottle, food, the rod, a held book) | ok: `TouchToward` refuses while the hand is taken; the act runs, the item goes to the pocket, the carried thing stays |
| all × leading or riding a bike | ok: nothing of the town is offered (`bCalm`) |
| all × seated | ok: `TouchThing` skips a seated hero; the act runs |
| bubliki × standing back from the window (behind the riser) | ok: no hand (out of reach), the seller's words carry it; fixed in the data: the thing is at the string's room end, past the riser, so standing under it the reach works |
| matryoshka × reaching over the riser | fixed before commit: the look point is over the big doll's head at the high step's edge (0.8 m from the shoulder), not at her waist on the low step (0.94 m, at the limit) |
| window pieces × the developer teleport | fixed before commit: the things face the room (yaw 180), so `city.pt.r11_samovar` lands inside the shop, not on the promenade outside the glass |
| cake/samovar/bubliki × the price | fixed in bdab9306: 15/3/6 roubles undercut the bar and counters a step away; now 22/12/15, their counters' prices |
| cake/samovar/bubliki × the staff away, no money | ok: the staff or money words; nothing counted (citysim) |
| all promenade × closing time, the barber's Monday | ok: each unit's own closed words (`city.pu.closed.<trade>.*`), nothing given (citysim: the café at 22, the bakery after 19, the barber on Monday) |
| library × Monday, night | ok: the library's closed words (citysim: Monday) |
| seeds/still life × night | ok: open at any hour (the residents' open flats, as their other things); the still life has words at every hour (citysim, 24 hours) |
| all × save/load mid-act | ok: `ResetHeroState` ends the page; stamps, once-lines and today's counts are in the save (citysim) |
| all × gamepad | as every city thing (its E and the gamepad twin); nothing new bound |
| all × language switch | ok: prompts and lines are keys in three tables (citysim checks each prompt in ru, en and ja) |

## Checks run

* `python3 tools/city/interiors.py --check`: check ok (4088 things; collections prom_touch:5, lib_corners:3); a rerun of
  `tools/city/interiors.py` leaves the tree clean.
* `python3 blender/city/build_city.py -- promenade_unit,capsule_library,stacked_boxes,pilotis_curve_slab --no-render` (pip bpy
  5.3): run twice, the exports reproduce the committed jsons; against the base only `things` and `spots` differ.
* `bash tools/citysim/run.sh`: 901 passed, 0 failed (new: `tools/citysim/touch11checks.h`).
* `python3 tools/town/town_rooms.py --check`: ok (13 rooms, 444 slots); `--ways P-LIBRARY` deterministic on a rerun;
  `tools/peoplesim/check_slot_spacing.py`: ok; `bash tools/peoplesim/run.sh test`: all ok.
* `python3 tools/city/reach_audit.py promenade_unit capsule_library stacked_boxes pilotis_curve_slab`: 0 errors, 8 warnings, all
  older things (the pods' telescopes, the dumpling house's switch, the photo studio's negatives), none of the new ones.
* `python3 tools/city/quest_audit.py`: 0 errors (6 old warnings). `python3 tools/city/silent_sounds_audit.py --strict`: exit 0
  (`rest_plate`, `rest_pour`, `food_wrap`, `sail_block_click`, `mouse_clicks`, `sail_bump_wood`, `diary_page`, `diary_pages`,
  `rest_clink`: imported one-shots).
* `python3 tools/check_unity_names.py`: 0 duplicated names. `tools/check_localization.py`, `tools/check_data.py`: only the
  old missing item icons (the four items given here, pastry, tea, bubliki and seeds_dill, have theirs).

## Must be seen in the engine

1. `city.pt.r11_samovar` (W1-U12, 11:00): E at the samovar on the sill: the hand must land on its tap, not through the
   glass; with the seller near the counter the glass must pass hand to hand.
2. A bakery (W1-U07) in the morning: stand under the right end of the bubliki string (beside the riser, by the door side of
   the window) and press E: the hand must go up to a ring; from behind the riser no hand at all, no arm thrown back.
3. A souvenir shop (W1-U06): E at the red matryoshka family on the riser's low step: the hand must reach over the high step's
   model boats to the big doll's head and stay 0.8 s.
4. `city.pt.r11_dryer` (W1-U09): E at the hood dryer's column: a straight-fingered press at 1.1 m, the click; nothing hums.
5. `city.pt.r11_library`: the ladder (the grip on the rail at 1.15 m), then the new books' island (the finger at the covers
   beside the «новинки» card) and the newspaper poles by the door (from the hall's side); the librarian should stop at the
   ladder and the island on her rounds.
6. `city.pt.r11_seeds` and `city.pt.r11_still`: the pinch at the seed cabinet's drawers on Agata's table, the fingertips at
   the still life's apple; neither must hide the prompt of the stool, the easel or the paints beside them.

## Open doubts

* The promenade units' walked places (`town_places.json`) were made once by `town_life.py`'s full run and are not remade from
  the exports (`unit_room` is not an add-on), so the stand and seat spots added here (`window_cake`, `samovar`, `matryoshka`,
  `dryer_seat`) are exported but nobody walks to them yet, like the spots of the units' earlier passes (the bakery's `cat`,
  `shifts`, `radio`). Remaking the units' places would move every unit's regulars: not this round's change.
* The hand-off of the cake, the tea and the bubliki happens only when the unit's staff stand within 2.6 m of the hero; the
  sills are 2-4 m from the counters, so mostly the item goes into the pocket with no hand-off, as every staffed purchase
  away from its counter.
* The hood dryer has no running sound: its hum would be a loop, and no act plays one; the words carry it.
* A touch's palm stays at its world point if he walks off in its last 0.2 s (every city touch does this).
* The bubliki ring at 2.2 m and the matryoshka over the riser are near `TouchToward`'s reach (0.78 and 0.8 of 0.94 m): a tall
  stance or a step back loses the hand (the act still runs).
* «Маркыч» in the ladder's note and the still life is the pilotis flat's painter (`okada_easel`, `city.t4h1.canvas.*`); «С.
  Фам» on the new books' bookmark is Solveig Pham of 3-03 (`t_pham_solveig`): cross-references in words only.
