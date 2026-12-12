# Town backlog: interiors, things to do, small quests

The work list for making the town of Lyudmilovsk alive inside its buildings. It never runs out on purpose: when a tier
is done, the next pass on the same building goes deeper (more rooms, more to do, voices, stories). How the parts fit:
[city_interiors.md](city_interiors.md). Buildings: [city_buildings.md](city_buildings.md). Plan: [city_plan.md](city_plan.md).

Status marks: `[ ]` not started, `[~]` in work, `[x]` done and checked in the Blender preview, `[U]` also checked in
Unreal on the Mac. Whoever takes an item writes their mark and the date here.

## How one building pass goes

1. **Furnish** (`blender/city/buildings/<type>.py`, the shared `interior_kit.py`): every enterable room gets furniture
   that says what the room is, dressing on the surfaces, wall pictures from the atlas. Check with
   `shoot_interior.py` (eye-level shots and a plan view) and the lint of `build_city.py` (0 stretched UVs).
2. **Things**: every object the hero would want to touch gets a `B.thing(...)`.
3. **Content**: acts, lines in ru/en/ja, shop stocks, in `tools/city/content/`; `python3 tools/city/interiors.py --check`.
4. **Life**: spots for the townsfolk (`B.spot`) match the new furniture; `tools/town/town_life.py` rerun.
5. **Unreal** (Mac): build glb, `unreal/scripts/import_city.sh`, `test_city_things.sh`, shots, a bench of the plot
   against main (perf checklist: alone, frame and memory).
6. **Later passes**: a small quest, voiced lines of the staff, sounds of the room, a festival variant.

## P0: the framework (everything else stands on it)

- [~] Contract and tools: `docs/city_interiors.md`, `B.thing`, `shoot_interior.py` (2026-11-13)
- [~] Furniture kit `interior_kit.py` (~70 pieces) and the picture atlas `CT_Atlas`
- [~] `ULyudCityThings` + `CityThingsModel.h` + `tools/citysim`
- [~] Data compiler `tools/city/interiors.py`, default acts, first content layer, developer-mode teleports
- [ ] First Mac build and import; fix what the compiler and the editor say
- [~] Sitting and lying poses for the hero on any seat or bed of a building (2026-11-13, not compiled yet): sitting is the
  real seated pose (`SitOn`: checked floor, a free spot to stand up to, a look cone, never stuck: anchor gone, load while
  seated, re-sit, held seats); lying is still the pillow camera (no lying pose for the hero): a slow settle toward the
  window, the sleep-until-hour chooser on `sleep` beds. Open: a real lying pose (needs an animation for the hero's skeleton),
  a `cone` prop per seat where 110° is wrong
- [~] The reading page (2026-11-13, not compiled yet): `SLyudCityBook`, `texts` with pages and alternatives, E/A/D and
  arrows, the page remembered, minutes per page, a stamp per text, the `read` line condition, the Read list, six texts on
  shelves, boards and the daily paper. The "screen" (subtitles) was done earlier; film stills and exhibit pictures are not
  (no pictures in the view yet)

## P1: public buildings, first pass (the places a new player walks into)

| Plot | Building | Rooms and what to do there | Status |
|---|---|---|---|
| P-LIBRARY | capsule_library | hall with shelves by topic, lending desk (bird guide for the ornithologist quest), card catalogue, reading pods with different moods on three levels, periodicals table, children's corner, a quiet librarian's office | [x] content 2026-11-13: lending desks sell the bird guide, 12 shelf topics + pods, catalogue, rules; the office door answers a knock by the hour (2026-11-27, "Coins, scales and strips") |
| P-STORE | department_store | two floors of departments (groceries, fabrics, clothes, shoes, toys, records and radios, household, stationery, sports and fishing), tills, a cloakroom, a café corner, a lost-and-found | [x] content 2026-11-13: 8 department shops, cafeteria, shoes (talk), toy house, records/radio catalogue; thin: no clothes, toys or records to buy (no items) |
| P-CAFE | saucer_pavilion | café «Тарелка»: bar, tables by the ring window, jukebox, an ice-cream counter, telescope on the gallery | [x] content 2026-11-13: bar and ice-cream counter shops, jukebox, telescope |
| P-CLUB2 | workers_club | house of culture «Рассвет»: foyer with ticket office and buffet, cinema hall (film sessions by the clock), hobby rooms (chess, radio, dance), cloakroom, poster wall | [x] content 2026-11-13: cinema (projectionist), tickets (clerk), buffet, cloakroom, chess, dance, radio bench; thin: the film is lines only (no screen) |
| P-CLUB3 | cog_club | club «Шестерня»: drum foyer, billiards, table tennis, model-makers' workshop, photo lab, small stage, library corner | [x] content 2026-11-13: billiards, table tennis, darkroom, arcade, photo booth, stage, library desk (talk); thin: the club library lends nothing |
| P-T3SPORT | culture_block | sports hall (basketball, wall bars, mats), weights room, pool lanes if the shell allows, changing rooms, art workshops in the brick shed (easel, potter's wheel) | [x] content 2026-11-13: apparatus incl. vaulting horse and mats, weights, bikes, art shed, reception (talk), buffet; thin: no pool lanes |
| P-SCHOOL | school | classroom (desks, blackboard), biology room with a skeleton, gym, canteen, the wall newspaper, a music room with a piano | [x] content 2026-11-13: lesson (teacher), blackboards, biology room, gym, music room; thin: no canteen counter |
| P-CLINIC | clinic | reception, waiting row, doctor's room (scales, eye chart, couch), pharmacy kiosk, health posters | [x] content 2026-11-13: registry (talk), pharmacy shop, scales, eye chart, check-up, couches nap; thin: the pharmacy has no medicine items |
| P-HALL | shell_chapel_hall | hall «Своды»: foyer with exhibition, stage hall, dance room with bar, kitchen | [x] content 2026-11-13: stage, choir, pianos, dance, bar, cloakroom, kitchen (stove, sink, cooking) |
| P-MARKET | shell_market | 16 stalls with real goods, scales, the market office board, a tea stand | [x] content 2026-11-13: 16 stalls, tea counter, office (talk), scales; thin: butcher and fishmonger are talk only |
| P-FAIR | wave_canopy | five kiosks with stocks, benches, the fair notice board | [x] content 2026-11-13: five kiosk shops by trade, notice board; the fair games declared again on the kiosks (2026-11-13, stories pass): ring toss on the ice-cream kiosk's bottles, lottery on the press kiosk's shelf, fortune globe and shooting gallery at the toy kiosk, strongman by the snack kiosk's crates; thin: no strongman/shooting-gallery models of their own |
| P-SANATORIUM | round_sanatorium | reception, dining hall, mineral-water pump room, a treatment room, the winter garden; one guest room to rest in | [x] content 2026-11-13: reception shop, dining buffet, pump room, treatment couches nap, piano, cloakroom; stories pass: `couch_b` is a paid night (80 rub., the receptionist, till 7) |
| P-PIER | hyperboloid_tower | keeper's room, the lamp gallery with a telescope, the log book | [x] content 2026-11-13: log book, radio, telescope, keeper's bed (nap), gallery views |
| P-KIOSK1..6 | bus_stop_kiosk | six kiosks, each its own trade (papers, ice cream, tobacco, flowers, tickets, repairs) | [x] content 2026-11-13: papers, postcards, timetable, lost-and-found; stories pass: 1 papers, 2 ice cream (shop, freezer chest), 3 tobacco (shop), 4 flowers (talk, buckets), 5 cable-car information (talk, own timetable), 6 repairs (talk, tray of unclaimed things), each its own price board; thin: the six models still all look like the newspaper kiosk, flowers/cable car/repairs sell nothing (no items) |
| P-LIFEGUARD1,2 | lifeguard_tower | cabin with binoculars, flags board, first-aid box, the log of water temperature | [x] content 2026-11-13: binoculars, flags board, first aid; thin: the temperature log reads as a view |
| P-WAVE | wave_tower (mixed) | shopping arcade under the tower: six shops, a hairdresser, a savings bank counter | [x] content 2026-11-13: bakery, records (talk), bookshop, hardware (bird feed, feeders), savings bank (talk), salon, fabrics, toys; the plot has no staff, so they run unstaffed 9-20 Mon-Sat (`@open`) |
| P-T4H2 | ribbon_corner_block (mixed) | ground-floor shop and laundry, roof solarium | [x] content 2026-11-13: corner grocery (unstaffed 9-20), laundry, roof solarium |
| P-T2H2, P-T3H3 | commune_slab (mixed) | communal hall: canteen, reading corner, the house committee board | [x] content 2026-11-13: canteen (unstaffed 8-19 Mon-Sat), reading shelves, house committee board, laundry, gym corner |

## P2: houses (lobbies, stairs, one open flat each)

Every residential building gets a lobby that feels lived in (mailboxes, a notice board, a concierge's chair, prams,
bikes, plants, a radio), and ONE flat with an open door: a named resident from the town-life data lives there, the
furniture tells their story, and they have something small for the hero to do.

- [~] P-SERPENTINE serpentine_slab: lobby by lobby (6 entrances), the long gallery, a pensioner's flat with an aquarium (2026-12-12, branch interiors-1212-serpentine): the 3 lobbies (6 doors) made distinct (lifts to the gallery in the end lobbies, the concierge's kettle/chair/key board, a bike pump, a second pram, a dated notice), the far gallery (airer, mats, geraniums, a bench and lamp at the bend), flat 1-19 of Dariush and Zhanar Pemberton with the big tank (look, feed daily, pump, tank light switch, Bosun), tea, quest home_pemberton; Colette's 1-17 untouched
- [ ] P-UNITE unite_block: the shopping street at mid-height, the roof terrace (paddling pool, running track), a duplex flat
- [ ] P-SERPENTINE serpentine_slab: lobby by lobby (6 entrances), the long gallery, a pensioner's flat with an aquarium
- [~] P-UNITE unite_block: the shopping street at mid-height, the roof terrace (paddling pool, running track), a duplex flat
  (2026-12-12, branch interiors-1212-unite): Priya Tulegenova's 5-12 is a true duplex now (double-height living room at a
  two-storey window, a gallery with her letter desk, bedroom at the back, china cabinet); the house services behind the barber's
  (laundry with a folding job, post window shop, parcels, P.O. boxes, forms); barber's shelf and waiting bench; the roof's sun
  deck (loungers, parasols), a clock for the lap (`{time}`), the pool's splash in May-Sep and winter words, the sculpted stack
  and an hourglass intake; quest `un_parcel`. Thin: no ALyudPostbox for letters in the post room (the letters system places them)
- [~] P-CAPSULE, P-T5H1 capsule_tower: lobby, one capsule (bed, round window, tape recorder). Stories 2026-11-13: Ilmar Singh, radio
  amateur caretaker (quest `home_singh`, answered from the cluster); Nora Kravets, a student (quest `home_kravets`, tides from the lighthouse log)
  [~] Round 3 (2026-12-12, branch interiors-1212-capsule): both capsules answer the touch (round window by the hour, Ilmar's
  transceiver to tune / Nora's cassettes to choose as pick scenes, bed drawer, photo with a back, note of the day, kettle, QSL wall,
  lecture notes by weekday), radio logs on both front desks, four shut doors of real neighbours on the lift landings, quest `capsule_qsl`.
- [~] P-T1H4 capsule_cluster: bridges, a paired capsule studio of a radio amateur. Stories 2026-11-13: Gunnar Okafor (quest
  `home_okafor`: a tune off the air found on the Saucer's jukebox)
- [~] P-T1H1, P-T2H1 cube_houses: one tilted cube house inside (three levels, sloping walls) (2026-12-12, branch interiors-1212-cube): P-T2H1's cube is the Duboviks' home of three levels (steep stair in the pillar as a storey link, living level with kitchen, kettle, record player, window that opens, tackle cupboard under a real open flight; bedrooms with two low beds under the slope, Mette's greenhouse and Lift the snail; the nook under a new glass ridge with Ananya's telescope, reached from below); both plots' decks got letter boxes in every pillar, pot plants and a bike rack. P-T1H1 keeps its two-level lift cube; (2026-12-12, branch interiors-1212-cube2) P-T1H1's last cube (c5) is the Berzins sisters' deep home on the same code (Isla the choir leader's metronome, scores, music stand and a kettle that whistles an A; Marketa's keyboard, homework, glockenspiel, song book and tin in the nook; quest home_cube_c "An A for Marketa"); the flatmates' fridge notes, back view and tip switch made reachable
  `home_okafor`: a tune off the air found on the Saucer's jukebox). (2026-12-12, branch interiors-1212-cluster) Round 3:
  a second set tuned by the hour, the rotator box for night DX (three far stations after 22, quest `home_okafor_dx`), a
  soldering iron, cupboard, Gunnar's photo and note of the day, the cat and the washing on the level-1 bridges, four shut
  doors of real neighbours (1-03 Acosta, 2-03 Zhuravleva, 3-05 Tadesse, 4-03 Tehrani); citysim `CapsuleClusterChecks`
- [ ] P-T1H1, P-T2H1 cube_houses: one tilted cube house inside (three levels, sloping walls)
- [~] P-T1H2 cobogo_house: garden under the pilotis, the free curved stair, a flat with a breeze-block shadow pattern. Stories
  2026-11-13: Viktor Sergeyevich Holm, retired navigator (quest `home_holm`: the forecast for his watch log)
- [~] P-T1H3, P-T3H1 twin_cylinder_house: the studio drum with the hexagon windows (a painter's workshop). Stories 2026-11-13; deepened 2026-12-12 (branch interiors-1212-cyl): a weekly sun canvas, brushes, potter's wheel and kiln with a Saturday firing, a curved stair (creaky 7th step) to a furnished living drum (kitchen, tea, photos, notes, wardrobe), quest home_tadesse_sun.
  (2026-12-12, branch interiors-1212-cobogo): garden hammock, bird bath (needs water from the tap), kids' bikes, the cobogo
  shade that moves with the hour; a thing at every stair turn (geranium, the cat's saucer, a ship's bell on top); five
  named neighbours' doors on the gallery (townsfolk households, lines by hour); Holm's plan chest of charts, chronometer
  wound daily with the log following the weather, ship in a bottle; quest `t1h2_watch` (Eight Bells)
- [~] P-T1H3, P-T3H1 twin_cylinder_house: the studio drum with the hexagon windows (a painter's workshop). Stories 2026-11-13:
  Valentina Tadesse's fish (quest `home_tadesse`), Mads Okonkwo's pottery and Emiliano's clay whale (quest `home_okonkwo`)
- [~] P-T1H5 origami_row: one folded house (a family with three children). Stories 2026-11-13: the Santos family (quest
  `home_santos`: Venus through the loft telescope)
- [~] P-T3H2 stacked_boxes: canyon stair-streets, a roof-garden flat (2026-12-12, branch interiors-1212-boxes): Solveig Pham
  (3-03) keeps her grandmother Agata's roof garden (garden tap and can, daily beds, deck chair, feeder, photo, note of the
  day; quests `home_brandt`, `t3_tomato`); letter boxes at every canyon door, five neighbours' doors with plates and sounds
  by the hour, chalk, bowls, lamps, lobby radio and letter boxes
  `home_santos`: Venus through the loft telescope). (2026-12-12, branch interiors-1212-origami) the garden (swing, sandpit,
  bikes, hopscotch vs Santiago Hakobyan), name plates with the neighbours' sounds, the hall's bags and height marks, a kitchen
  that answers (kettle, cupboard, fridge, table laid by the hour, note), the parents' photo and wardrobe, the toy box and the
  drawing of the week, the loft railway and dolls' house; quest `t1h5_express`, collection `t1h5_santos`
- [ ] P-T3H2 stacked_boxes: canyon stair-streets, a roof-garden flat
- [~] P-T4H1 pilotis_curve_slab: lobby with the azulejo panel, the caretaker's room. Stories 2026-11-13: Lev Markovich Okada,
  retired painter (quest `home_okada`), the caretaker Toivo Asanov
- [~] P-T4H2 ribbon_corner_block: the lived-in house (2026-12-12, branch interiors-1212-corner): the open corner flat 3-01 of
  Ilze Mansour (writer) and Soren Mansour (programmer, an owl), who talk in notes (window seat where the ribbon meets the end
  window, typewriter and draft, terminal, kettle, photo; quest `home_mansour`: the landings for her chapter; `rcb_mitten`: a pair
  for the red mitten on the landing's radiator), the glass drum's
  four different landings, the lobby's duty corner, closed leaves in every flat door, four real neighbours sounding by the hour
  retired painter (quest `home_okada`), the caretaker Toivo Asanov. (2026-12-12, branch interiors-1212-pilotis) Toivo's
  working room answers the touch (key board, repair book by the weekday, tool wall with a paid morning round: 15 roubles once
  a day, Sat and rain 20, closed Sun; bench vice, mop, kettle), a six-picture azulejo panel and the house notices in the lobby,
  a pram and bikes under the pilotis, five shut doors of real neighbours heard by the hour, Okada's paints, window and a
  canvas that changes over the week (dress sets); quest `t4_toivo`; content `x_p_t4h1.json`, citysim `pilotischecks.h`
- [ ] P-BRIDGEHOUSE stacked_beam_tower: lobby, the gallery view room at 32 m
- [~] P-RISER1, P-RISER2 terrace_riser_housing: terrace gardens, one maisonette. Stories 2026-11-13: the Girmas' sunspots
  (quest `home_girma`), the seamstress Rimma Aoki (quest `home_aoki`). (2026-12-12, branch interiors-1212-riser) Gardens on
  every step answer a touch (beds to water: set `riser_beds`; washing lines, samovar with a daily tea, mangal, wind chimes,
  the house cat, views), landing benches and each house's cleaning rota; the maisonette's kettle, cupboard, wardrobe, photo,
  note, mirror; Tomo's drawing table; Rimma's workroom (button tin: set `aoki_buttons`; a dress that grows over the week; a
  paid seam on the Chaika) and quest `riser_sun_button` (`tools/city/content/x_p_riser.json`). Rimma Aoki is not in
  townsfolk.json (P-RISER2/4-01 has nobody): she lives only in the stories
- [ ] Wall dwellings W2..W5 (520 doors): ten "open door" interiors spread along the walls

## P3: the promenade and its 32 units

The seawall W1 holds 32 shop units (cafés, a fish shop, a bakery, a bookstall, a barber, a photo studio, a workshop,
rental, souvenirs, a dumpling house, a cheburek house, a beer bar). Each is now a room behind the wall's face
(`promenade_unit`, [city_interiors.md](city_interiors.md) "Promenade units").

- [x] One room behind each kind of unit (12 dressings of `promenade_unit`, placed at all 32 units; 2026-11-13). Unreal
  (`[U]`) waits for the Mac: terrain + world mesh rebuild, import, place
- [~] Stocks and acts for each kind: shops and services on the counters (the life sim's roles), the barber's haircut,
  the photo studio's portrait (`photo_portrait`), the photo booth, darts, the workbench (2026-11-13); the photo desk's own
  talk (`photo_desk`), the bookstalls' sale tables (`read_poetry_sale`). Still to do: the portrait as a diary item, the
  haircut changing the hero's look
- [x] Rental (2026-11-21, city_interiors.md "The rental's beach set"): the key board hires a deck chair and a parasol
  for the day (set up on the beach, sat in, a sunbath), the oars hire the rowing boat for the day (the mooring asks no
  rent then). Bicycles stay free to ride (no hire in the bikes' code); the counter still talks (`rentals`)
- [x] Unit windows (2026-11-21, city_interiors.md "Shop windows"): see-through shop glass, the real room behind it; the
  lit pane only from far. Awaits the Mac: world mesh re-import, a look at dusk, a bench along the promenade
- [x] Signboards for fish, rental, workshop, souvenirs (2026-11-21: the atlas' late cells `sign_fish`, `sign_rental`,
  `sign_workshop`, `sign_souvenirs`, `tools/city/atlas.py` `SIGNS_LATE`; the Mac regenerates the atlas)

## P4: small quests and stories (after the rooms exist)

- [~] First batch of side quests from the content layer (town tour, a day at the library, a film at «Рассвет», chess at
  the club, a check-up at the clinic, the photo booth, the department store errand, mineral water, a school lesson); ten
  home quests `home_*` (2026-11-13, one per open home, 2-3 stages, `do <story act>`/`visit`)
- [~] One story per public building told by its boards and shelves over several game days (notices change by date).
  2026-11-13: the regulars' notices (`city.reg.*`, after the generic ones) at the library (a book back from 1968), «Шестерня»
  (the chess clock), «Тарелка» (Kesha the parrot), the market (the jam contest), the department store (the yellow
  umbrella). Still open: the notices cycle, they don't change by date (needs the game to pick lines by day); the other
  public buildings; the lighthouse keepers' room has its own lines but no quest
- [~] Staff talk: each counter's staff has greetings and three topics (voice pinned per the voice rule). 2026-11-13:
  `topics` on acts and rules, a chooser on the page at a counter with its staff on shift (the speaker's name from the
  town's life, "Buy..." first, 1-9 / A-D + E), answers by hour, day, weather, festival, count, read, `did` and `heard`,
  heard topics saved and new ones marked, the stamp set `staff` (31), the quest event `ask`; 31 trades, 93 topics, 218
  answer lines in ru/en/ja (docs "Staff talk"). Model and citysim checked; the game side not built on the Mac yet. Still
  open: no voice (text only), the building agents' own counters (`ask_cook`, the library stamp desk, the lost-and-found,
  the culture block's reception) have no topics, `@open` unstaffed shops never talk
- [~] Festival variants of interiors (New Year tree in the store, lanterns in the café) tied to `ULyudFestivalSubsystem`.
  2026-11-13: lines by holiday (`"festival": "any" | "none" | <id>`) and by weather (`"weather": "rain"...`) in the model,
  citysim, interiors.py and the docs; holiday notices on 13 public boards and counters (club, cinema, prices, school wall
  newspaper, clinic, lost and found, timetable, counters, cashier, cloakroom, tickets; New Year, lantern night and sea
  festival ones), rain and snow lines at the cloakrooms and counters. Still open: dressing (no geometry), the building agents'
  own boards
- [~] Collections (2026-11-13): stamps in the model (`collect` on an act, a line or a thing; `have`/`count` line conditions;
  saved), the HUD note "3 of 12", the page `lyud.City.Collections`, developer grant/clear; four sets: library shelf topics
  (15), films at «Рассвет» (its programme), jukebox records, bus-stop kiosks (6); chess opponents beaten (`chess_wins`, 6, a won
  chess game against a regular). Still open: cinema ticket stubs as items, a reward for a complete set, a page in the diary
- [~] Mini-games (2026-11-13): `game` on an act, three types (aim, rally, duel) played in the model (citysim), a panel,
  win/lose/draw lines, stamps, prizes, a daily limit, `Notify("win")`; on chess, billiards, darts, table tennis, table
  football, the fair's gallery, ring toss and strongman, the arcade, the hoop, and new checkers, dominoes, badminton acts
  (`what=`). Ten regulars of the clubs (real residents) play against the hero, each with a style, a skill and words. Not
  built on the Mac yet. Since 2026-11-20 every chess table likes chess (the last two, the flats' `holm_chess` and
  `santos_chess`, too), the checkers/dominoes/badminton things say `what=`, and three weekly tournaments run
  (docs/city_interiors.md "Tournaments"). Still open: the regulars are not seen sitting at the table (the life sim's side)

- [~] Townsfolk use the things (2026-11-13): `FindFreeThing`, `ClaimThing`/`ReleaseThing`, `GetThingsOfPlot` on
  `ULyudCityThings` (docs "API for townsfolk"); the hero is refused a held seat. The people's life side is the npc-manners
  thread's
- [x] Side quests from several content files (`quests` in any content file, `x_<building>.json`), 2026-11-13

## P5: quality passes that never end

- [~] Lifts and storey links (2026-11-13): `to` / `floors` / `oneway` on a door thing, a rule or its act; a chooser for
  several stops, a fade, the hero put on a traced floor in front of the arrival door with a capsule test (none fits: he
  stays), 20 game seconds; `--check` asks every stop to exist and to have a way back; model and citysim checked, docs
  "Lifts and storey links", `lyud.City.Go`, `interiors.lift_nearest`. Not built on the Mac yet. Still open: no building
  declares a link yet (the unite block, the stacked beam tower and the capsule towers' modules), no lift sound or doors
  that open

- [~] Things that only printed a line, first depth pass (2026-11-27, city_interiors.md "Coins, scales and strips"): the
  payphones dial (the speaking clock, numbers torn off the bus-stop notices), the bus-stop weighing machine and the fair's
  globe give fortune cards, the clinic's scales say the weight, the fountains and the clinic's cooler are held to the mark,
  «Морской бой» at the Cog, the library's and the store's staff doors answer a knock, the lobby magazines are taken. Not
  built on the Mac yet. Still open: a soda-water machine (needs a mesh), the silent sound ids
- [ ] Unique wall art per building from the atlas (no picture repeated inside one room)
- [~] Room sounds (reverb by room size, clock ticks, a radio behind a wall, the store's tannoy). 2026-11-13: room tones
  by data (`tones`, `tone_by`: a quiet loop and sparse one-shots per plot, its own when shut; one pooled 2D component,
  checked five times a second), ten tones on 50 plots from existing sounds; every act `sound` checked, 16 aliases onto
  existing ids, the 56 still missing listed in docs "Sound ids". Not built on the Mac yet. Still open: no reverb, no
  clock tick or radio files (no new audio in this pass), the tannoy; the Diary wavs (page turns) are not imported yet
- [~] Wall clocks and light switches (2026-11-13): `look_clock` with `{time}` lines, `what=switch` turns the room lamps
  (`B.lamp`) round it on or off till the hero leaves the plot. Still open: no building declares a clock or a switch yet
  (the building modules' things), no ticking sound (no file), the lamp's fitting does not change, only its light
- [~] Night state of public rooms (closed: chairs on tables, a single lamp, the cleaner at work 7-10). 2026-11-13: by data
  (`closed` on a rule or an act, `closed_by` per plot, type or plot kind): the café, both clubs, the library, the market
  and the store say what is closed instead of refusing (149 things). 2026-11-21 (item 29, docs/city_night.md): chairs up
  on the tables, the one lamp left on (lamp kind "closed"), the cleaner's bucket and damp floor, two cleaners and the
  store's night watchman in town life; still open: Mac build and shots, the market and the school
- [ ] Seasonal dressing (wet umbrellas by doors on rain days, coats on racks in winter)
- [ ] Townsfolk use every new seat, table and counter (spots follow the furniture)
- [ ] New goods with their own icons (needs the paid icon generation to be approved): stationery, toys, records,
  fabrics, pharmacy goods, market vegetables, bakery, flowers
- [ ] Perf audit per plot after each pass (triangles of detail meshes, lamps in reach, things per plot)

## Notes for whoever works on a building

- Use only item ids that exist until icons for new ones are approved.
- Every text in ru, en and ja (localization skill); Russian is the source.
- Check UV overlap and visible artefacts on every asset before showing it.
- Furniture never blocks a door, a stair or a townsperson's spot; run `interior_kit.check(B)`.
- Keep ids of things stable: saves and quests refer to them.

## Morning list, 2026-11-14 (seen, not fixed)

- Mac walk tests: bridge house floor 4, stacked_boxes decks, cube house lift-only routing (P-T1H1) and the Duboviks' stair links and open flight (P-T2H1), capsule tower bridge landings, wave tower roof canopy (low near x 20), serpentine stair, cog club rings, terrace riser back strip, lifeguard ladder links.
- commune_slab: the hall_wallnews poster still hangs in front of the big window.
- Not checked closely: kiosks 4 and 5; promenade variants rental, workshop, souvenirs, barber, books, cafe.
- staff_* work spots and the fair roundabout operator need roles in town_life.py.
- Reach audit leftovers (3 errors: school kit_clock_6, wave fabric_clock and wave_prize_shelf, all high or behind a counter on purpose; 58 warnings): cog_club swap_shelf (the cube house fridge nook and tip switch fixed on interiors-1212-cube2).
- Quest audit warnings (5): four quests without a reward (cinema_night, photo_strip, mineral_water, school_lesson), home_okafor's café stage.
- t1h1 cu.post.m («Утро…») also shows at night (0 to 9 h); the t1h2 quest ending does not mention its 30 roubles.
- Dialogue: PlayerBusy() / HandleKey two-line change (see city_interiors.md, open points for other threads).
- Waits for the owner (paid generation): 56 silent sound ids; icons for new shop items; atlas cells «ЦВЕТЫ», «ТИР», meat labels, a music board.
