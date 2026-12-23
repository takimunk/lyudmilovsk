# Quest pass 1222: the generated quests (city, ship, wall flats, sailing, kites)

## The split

Two passes ran side by side on 2026-12-22. The rule that keeps them apart:

- **This pass (worktree `qcity`, branch `quests-polish-city-1222`)**: every quest of `Content/UI/quests.json` whose line
  carries `"from": "tools/city/interiors.py"` (164: the content files `tools/city/content/*.json`: `home_*`, `tq`-less town
  quests, `unit_*`, `prom_*`, `clinic_*`, `school_*`, `wf_*` (x_wall_flats.json), `sail_*` (x_sailing_quests.json),
  `wfair_*`...) or `"from": "tools/ship/cruise_talk.py"` (14 `ship_*`), and the words of `kite_lesson`, `kite_poplar`,
  `kite_eight` that `tools/kites/town.py` writes into `Localization/quests/`. Changed only through the generators' sources
  (`tools/city/content/*`, `tools/ship/talk/*.txt` + `cruise_talk.py`, `tools/kites/town.py`), then the generators rerun.
- **The other pass (worktree `q`)**: every quest line of `quests.json` without a `"from"` (76: `awakening`, `waxwing`,
  `tq_*`, `tq2_*`, `tq3_*`, `fest_*`, `nh_*`, `yellow_arrow`...), hand-written in `quests.json`,
  `Localization/quests/strings_*.json` and `npc_dialogue.txt`, except the kite quests' generated words.
- Both may touch `quests.json` and `Localization/quests/strings_*.json`; each changes only the lines and keys of its own
  quests. `wall_flats.py` writes no quest (the `wf_*` quests are interiors.py's, from `x_wall_flats.json`).
- **First hour** (prologue to the first evening) is a third thread's: the generated quests that begin on the first walk
  into town (`city_tour` on reach town, `photo_strip` and `unit_*` on reach promenade, the four market quests on the visit
  that `town_road`'s bread sends the hero to) are scored but not changed here; findings in "For the first-hour review".

## How the quests were scored

Each quest was walked from its start event through every step's journal line, objective, target act and place to its
ending and what the town shows afterwards. Four scores, 1 to 5:

- **Clarity** (c): does each step's journal line say what to do and where? Lowered for a step whose line is a fragment
  (under ~45 characters) or names nothing to find; raised when every step names its place.
- **Map** (m): do the step targets agree with the places? 4 = every target is an act in the quest's own building or a
  map place; 3 = a step's act stands on more than three plots with no place to narrow it (any piano, any telescope); 5 =
  every reach/photo step has a map place. Town plots are not map places, so 5 is rare for interiors quests by design.
- **Ending** (e): 3 + a reward + a person who answers (a quoted line from the giver); minus one for a done line under
  70 characters.
- **Aftermath** (a): 1 = the town shows nothing once the quest is done; +1 for a line at the quest's place or giver gated
  on `<quest>.done` (or an existing done-gated dialogue/topic/collection line), +1 for a line that the quest made untrue
  being hidden or a time-driven story being held back until the deed (`hide` / `show`), +1 for an existing
  `line.*.<quest>.done` remark (the `wf_*` residents had these).

The scores are a reading aid, not a test: the mechanical part was a script over the built tables, then corrected by hand
where the script could not see (existing collection lines for `fair_prize_run`, `hall_audition`, `home_tulegenova`).

## Scores, before and after

- clarity: before 3:10 4:102 5:66 (mean 4.31), after 3:5 4:107 5:66 (mean 4.34)
- map: before 3:18 4:151 5:9 (mean 3.95), after 3:18 4:151 5:9 (mean 3.95)
- ending: before 3:3 4:65 5:110 (mean 4.60), after 3:1 4:67 5:110 (mean 4.61)
- aftermath: before 1:153 2:19 3:6 (mean 1.17), after 1:37 2:99 3:32 4:10 (mean 2.08)

178 quests (164 interiors, 14 ship). "fh" = first hour, scored only. "after" = entries in `x_quest_after.json`.

| quest | from | c | m | e | a | after |
|---|---|---|---|---|---|---|
| ship_voyage | ship | 5 | 4 | 4 | 2 |  |
| ship_cat | ship | 5 | 4 | 4 | 3 |  |
| ship_telegram | ship | 5 | 4 | 5 | 2 |  |
| ship_sharp | ship | 5 | 4 | 4 | 1 |  |
| ship_sharp_word | ship | 5 | 4 | 4 | 2 |  |
| ship_sharp_report | ship | 4 | 4 | 4 | 2 |  |
| ship_pilot | ship | 5 | 4 | 4 | 2 |  |
| ship_waltz | ship | 5 | 4 | 5 | 3 |  |
| ship_watch | ship | 5 | 4 | 4 | 3 |  |
| ship_diesel | ship | 5 | 4 | 4 | 3 |  |
| ship_birds | ship | 5 | 4 | 4 | 3 |  |
| ship_games | ship | 4 | 4 | 5 | 1 |  |
| ship_key | ship | 5 | 4 | 4 | 2 |  |
| ship_captain | ship | 5 | 4 | 5 | 3 |  |
| city_tour | fh | 5 | 4 | 4 | 1 |  |
| library_day | city | 5 | 3 | 5 | 1 |  |
| cinema_night | city | 5 | 4 | 3→4 | 1 |  |
| first_chess | city | 4 | 3 | 5 | 1→2 | cog_lounge_notice (line) |
| checkup | city | 4 | 4 | 5 | 1→2 | checkup (line) |
| photo_strip | fh | 4 | 3 | 3 | 1 |  |
| store_errand | city | 4 | 4 | 5 | 1 |  |
| mineral_water | city | 4 | 4 | 3→4 | 1 |  |
| school_lesson | city | 4 | 4 | 4 | 1→2 | school_desk (line) |
| home_holm | city | 5 | 4 | 5 | 1→2 | holm_write (line) |
| home_okada | city | 4 | 4 | 5 | 1→2 | okada_letter (line) |
| home_singh | city | 5 | 4 | 5 | 1→2 | singh_map (line) |
| home_kravets | city | 5 | 4 | 5 | 1→3 | kravets_chart (line, hide 2) |
| home_okafor | city | 4 | 3 | 5 | 1→2 | okafor_records (line) |
| home_tadesse | city | 4 | 4 | 5 | 1→2 | tadesse_aquarium (line) |
| home_okonkwo | city | 4 | 4 | 5 | 1→2 | okonkwo_wheel (line) |
| home_santos | city | 5 | 4 | 5 | 1→2 | santos_board (line) |
| home_girma | city | 4 | 4 | 5 | 1→3 | girma_calendar (line, hide 1) |
| home_aoki | city | 4 | 4 | 5 | 1→3 | aoki_machine (line, hide 1) |
| city_portrait | city | 4 | 5 | 5 | 1→2 | topic photo.city (line) |
| grandpa_portrait | city | 4 | 4 | 5 | 1→2 | topic repair.grandpa (line) |
| old_pier | city | 5 | 5 | 5 | 1→2 | topic keeper.pier (line) |
| maru_wall | city | 5 | 5 | 4 | 1→2 | topic cog.cl.maru (line) |
| amber_shore | city | 5 | 4 | 4 | 1→2 | topic souvenir.shore (line) |
| capsule_qsl | city | 4 | 4 | 5 | 1→3 | cap3_qsl (hide 1); cap3_radiolog (line) |
| prom_evening_card | city | 4 | 4 | 5 | 1 |  |
| soda_three_kopecks | city | 5 | 3 | 5 | 1→2 | topic news.soda (line) |
| kvass_plombir | city | 5 | 4 | 5 | 1→2 | topic street_kvass.float (line) |
| commune_cloud | city | 5 | 4 | 4 | 1→3 | cm_board_a (line, hide 3, show 1) |
| commune_cat | city | 4 | 4 | 4 | 1→3 | cm_board_b (line, hide 3, show 1); cm_lost_b (hide 1, show 1) |
| commune_charter | city | 4 | 4 | 5 | 1→2 | cm_samovar (line) |
| dnc_white_dance | city | 4 | 4 | 5 | 1→2 | hall_programme (line) |
| topi_plates | city | 5 | 5 | 5 | 1→2 | topic library.topi (line) |
| sea_hatch | city | 5 | 5 | 5 | 1→2 | topic lifeguard.hatch (line) |
| ship_farlight | city | 5 | 4 | 4 | 1 |  |
| job_book | city | 5 | 4 | 4 | 1 |  |
| own_supper | city | 5 | 4 | 4 | 1 |  |
| kitchen_recipes | city | 4 | 4 | 4 | 1 |  |
| kite_tree | city | 5 | 4 | 4 | 1 |  |
| home_hargreaves | city | 4 | 4 | 5 | 1→2 | bh_wind_gauge (line) |
| cafe_kefir | city | 4 | 4 | 4 | 1→2 | topic cafe.ck.sour (line) |
| cafe_kesha | city | 4 | 4 | 5 | 1→2 | kesha_perch (line) |
| cafe_guest | city | 4 | 4 | 5 | 1→2 | guest_book_sign (line) |
| capsule_reel | city | 4 | 4 | 5 | 1→3 | cap_news (line, hide 2, show 1) |
| clinic_fish | city | 4 | 4 | 5 | 1→3 | clinic_aquarium (line, hide 2, show 1) |
| clinic_ticket | city | 4 | 4 | 4 | 1→2 | clinic_dentist_door (line) |
| clinic_sharp | city | 4 | 4 | 5 | 1→2 | clinic_physio_bars (line) |
| clinic_card_book | city | 4 | 4 | 5 | 1→2 | clinic_card_book (line) |
| clinic_mitten | city | 4 | 4 | 4 | 1→3 | clinic_drawings (line, hide 1) |
| rassvet_reel | city | 4 | 3 | 5 | 1→2 | look_rassvet (line) |
| chess_ladder | city | 4 | 3 | 4 | 1→2 | look_chess_ladder (line) |
| cog_clock | city | 4 | 3 | 5 | 1→3 | cog_lounge_notice (line, hide 1) |
| cog_reader | city | 5 | 3 | 5 | 1→2 | cog_cart (line) |
| fair_record | city | 4 | 4 | 5 | 1→2 | fx_strongman_record (line) |
| fair_sandal | city | 4 | 4 | 4 | 1→3 | fx_fair_board (hide 3, show 1) |
| fair_prize_run | city | 4 | 4 | 5 | 2 |  |
| hall_premiere | city | 4 | 4 | 5 | 1→3 | hall_props (line, hide 1) |
| hall_dance_night | city | 4 | 4 | 5 | 1→2 | hall_dance_mirror (line) |
| hall_audition | city | 5 | 4 | 5 | 2 |  |
| kiosk_crossword | city | 4 | 4 | 5 | 1→3 | xk1_crossword (line, hide 2) |
| kiosk_watch | city | 4 | 4 | 5 | 1→3 | kiosk6_tray (line, hide 1) |
| kiosk_circuit | city | 4 | 4 | 5 | 1→2 | xk1_stamp (line) |
| library_chess_note | city | 4 | 3 | 5 | 1→2 | read_chess (line) |
| library_1968 | city | 4 | 4 | 5 | 1→2 | library_returned_shelf (line) |
| library_diary | city | 4 | 3 | 4 | 1 |  |
| lifeguard_sandal | city | 4 | 4 | 5 | 1→3 | lg_lost_board (hide 2, show 1) |
| lifeguard_thesis | city | 4 | 4 | 4 | 1→2 | lg_deck_chair (line) |
| lifeguard_rounds | city | 4 | 4 | 4 | 1→2 | lg2_binoculars (line) |
| jam_contest | fh | 4 | 4 | 5 | 1 |  |
| honest_weight | fh | 4 | 4 | 5 | 1 |  |
| market_haggler | fh | 5 | 4 | 4 | 1 |  |
| rows_walk | fh | 3 | 4 | 5 | 1 |  |
| px_maria | city | 5 | 4 | 5 | 1→2 | keeper_signal (line) |
| px_tea | city | 5 | 4 | 5 | 1→2 | keeper_stove (line) |
| px_bottle | city | 3→4 | 4 | 5 | 1→2 | px_bottlepost (line) |
| px_evening | city | 4 | 4 | 5 | 1→2 | px_moor (line) |
| riser_sun_button | city | 4 | 4 | 5 | 1→2 | aoki_dressform (line) |
| sanatorium_guests | city | 4 | 3 | 4 | 1→2 | look_pump_clock (line) |
| sanatorium_regime | city | 4 | 4 | 4 | 1→2 | sanatorium_mugs (line) |
| sanatorium_cure | city | 4 | 4 | 4 | 1→2 | sanatorium_quiet (line) |
| sanatorium_springs | city | 4 | 4 | 4 | 1→2 | sanatorium_watering (line) |
| sanatorium_course | city | 4 | 4 | 5 | 1→2 | san_walk (line) |
| school_bag | city | 4 | 4 | 5 | 1→3 | school_lostbox (line, hide 1) |
| school_concert | city | 3→4 | 3 | 4 | 1→3 | school_concert_poster (line, hide 1) |
| school_break | city | 4 | 4 | 4 | 1→2 | school_clubs_board (line) |
| school_hamster | city | 4 | 4 | 5 | 1→2 | school_water_plants (line) |
| school_rounds | city | 4 | 4 | 4 | 1→2 | school_yard_weather (line) |
| home_bauer | city | 5 | 4 | 5 | 1→2 | sp_b_dish (line) |
| serp_dominoes | city | 5 | 4 | 4 | 1 |  |
| home_pemberton | city | 5 | 4 | 4 | 1→3 | sp_p_bosun (line, hide 1) |
| store_umbrella | city | 5 | 4 | 5 | 1→2 | ps_umbrella_cloak (line, show 1) |
| store_fitting | city | 5 | 4 | 5 | 1→2 | ps_booth (line) |
| home_cube_a | city | 4 | 4 | 5 | 1→2 | t1h1_water (line) |
| home_cube_c | city | 3 | 4 | 5 | 1→2 | t1h1b_glock (line) |
| t1h2_card | city | 4 | 4 | 5 | 1→3 | t1h2_post (line, hide 3) |
| t1h2_watch | city | 5 | 4 | 5 | 1→2 | t1h2_chrono (line) |
| home_okafor_cq | city | 5 | 4 | 5 | 1→2 | t1h4_qsl (line) |
| home_okafor_dx | city | 3→4 | 4 | 5 | 1→2 | note_okafor (line) |
| t1h5_express | city | 5 | 4 | 5 | 1→2 | t1h5_trainlog (line) |
| home_cube_b | city | 4 | 4 | 5 | 1→3 | t2h1_treasure (line, hide 1) |
| home_brandt | city | 5 | 4 | 5 | 1→2 | t3_gtap (line) |
| t3_canyon | city | 4 | 4 | 4 | 1→2 | t3_swap (line) |
| t3_tomato | city | 4 | 4 | 5 | 1→2 | t3_d304 (line) |
| t3_left_eye | city | 5 | 3 | 5 | 1 |  |
| t3_fifth | city | 4 | 4 | 5 | 1→3 | t3_coach (hide 1, show 1) |
| t3_bowl | city | 4 | 4 | 5 | 1→2 | t3_ware (line) |
| t4_toivo | city | 4 | 4 | 4 | 1→2 | t4_log (line) |
| rcb_socks | city | 4 | 4 | 4 | 1→3 | rcb_socks (line, hide 1) |
| rcb_roof | city | 4 | 4 | 4 | 1→2 | rcb_tea (line) |
| rcb_sheet | city | 4 | 4 | 5 | 1→2 | rcb_fold (line) |
| home_mansour | city | 4 | 4 | 5 | 1→2 | rcb_m_type (line) |
| rcb_mitten | city | 5 | 4 | 5 | 1→2 | rcb_l2_whose (line) |
| capsule_cassette | city | 4 | 4 | 5 | 1→3 | t5h1_news (line, hide 2, show 1) |
| home_tulegenova | city | 5 | 4 | 5 | 2 |  |
| un_pingpong | city | 5 | 4 | 4 | 1 |  |
| un_parcel | city | 5 | 4 | 5 | 1→3 | un_t_parcel (line); un_t_desk (hide 1) |
| wave_loco | city | 4 | 4 | 4 | 1→3 | look_arcade_board (hide 2, show 1) |
| wave_bond | city | 3→4 | 4 | 5 | 1→3 | look_arcade_board (line, hide 1) |
| wave_record | city | 4 | 4 | 4 | 1→2 | wave_hiscores (line) |
| wave_roof | city | 3→4 | 3 | 4 | 1→2 | wave_roof_town (line) |
| wave_shops | city | 4 | 4 | 4 | 1→2 | wave_bakery_bread_day (line) |
| wave_net | city | 5 | 4 | 5 | 1→2 | wave_mv_note (line) |
| wave_catch | city | 4 | 4 | 5 | 1→2 | wave_rh_pipe (line) |
| alley_feeder | city | 3 | 4 | 4 | 1→2 | topic alley.feeder (line) |
| mayak_sunset | city | 4 | 5 | 4 | 1→2 | topic cable.sunset (line) |
| prom_good_news | city | 5 | 3 | 5 | 1→2 | pu_barber_chat (line) |
| prom_double_cream | city | 4 | 4 | 5 | 1→2 | pu_dumpling_chat (line) |
| prom_recount | city | 5 | 4 | 5 | 1→2 | pu_beer_chat (line) |
| prom_postcard | city | 4 | 4 | 5 | 1→2 | pu_souvenir_chat (line) |
| pev_summer_evening | city | 4 | 4 | 4 | 1 |  |
| rounds | city | 3 | 4 | 4 | 1 |  |
| sail_brave | city | 4 | 4 | 4 | 1→2 | sail_coach_desk (line) |
| sail_bottle | city | 4 | 5 | 5 | 1 |  |
| sail_lost_mark | city | 4 | 5 | 5 | 1→2 | sail_mast (line) |
| sail_bosun_boat | city | 4 | 4 | 4 | 1→2 | sail_old_hull (line) |
| sail_emblem | city | 5 | 4 | 4 | 1→2 | sail_photos (line) |
| sail_knots_town | city | 4 | 4 | 4 | 1 |  |
| sail_dry_kit | city | 3 | 4 | 4 | 1→2 | sail_hire (line) |
| sail_theory | city | 4 | 4 | 4 | 1→2 | sail_blackboard (line) |
| yard_seasons | city | 5 | 4 | 4 | 1→2 | street_rake (line) |
| falling_stars | city | 4 | 4 | 4 | 1 |  |
| room_settle | city | 4 | 3 | 5 | 1 |  |
| soda_round | city | 5 | 3 | 5 | 1 |  |
| street_hot_day | city | 4 | 4 | 5 | 1 |  |
| jupiter_moons | city | 5 | 4 | 5 | 1→2 | topic market.sky (line) |
| home_tadesse_sun | city | 4 | 4 | 5 | 1→2 | twin_sun_saved (line) |
| unit_valve | fh | 4 | 4 | 4 | 1 |  |
| unit_herring | fh | 4 | 4 | 5 | 1 |  |
| unit_regatta | fh | 4 | 4 | 5 | 1 |  |
| unit_stamps | fh | 4 | 4 | 4 | 1 |  |
| unit_picnic | fh | 4 | 4 | 4 | 1 |  |
| unit_cats | fh | 4 | 4 | 4 | 1 |  |
| wf_clocks | city | 5 | 4 | 5 | 2→4 | wf_clocks_longcase (line, hide 3) |
| wf_bosun | city | 5 | 4 | 5 | 2→4 | wf_bosun_basket (line, hide 1) |
| wf_doctor | city | 5 | 4 | 5 | 2→4 | wf_doctor_diary (line, hide 1) |
| wf_toys | city | 4 | 4 | 5 | 2→4 | wf_toys_bear (line, hide 2) |
| wf_photo | city | 5 | 4 | 5 | 2→4 | wf_photo_mags (line, hide 2) |
| wf_fisher | city | 5 | 4 | 5 | 2→4 | wf_fisher_tackle (line, hide 1) |
| wf_writer | city | 5 | 4 | 5 | 2→4 | wf_writer_basket (line, hide 2) |
| wf_piano | city | 5 | 4 | 5 | 2→4 | wf_piano_jar (line, hide 2) |
| wf_coder | city | 5 | 4 | 5 | 2→4 | wf_coder_mags (line, hide 2) |
| wf_keeper | city | 5 | 4 | 5 | 2→4 | wf_keeper_feeder (line, hide 2) |
| wfair_weekend | city | 4 | 4 | 4 | 1 |  |
| wfair_photos | city | 4 | 5 | 5 | 1→2 | topic wfair.cash.photos (line) |

## What changed

The weakest score by far was **aftermath**: 153 of 178 quests ended and the town said nothing about them again; many
boards told a story by the calendar (after N days) that ran on whether or not the hero did the deed, so a board could
say the cat was found while the hero was still looking, or keep asking for the parcel he had already carried.

1. **A template-level "after" section** for interiors.py (`tools/city/content/x_quest_after.json`, words in
   `strings/x_quest_after.json`, documented in `docs/city_interiors.md` "After a quest"). Per quest, at an existing act or
   topic: `k` adds a line gated on `<quest>.done` (the engine's existing `quest` line condition), `hide` gates lines the
   quest made untrue on `!<quest>.done`, `show` replaces a time story's `after`/`before` with `<quest>.done`. The generator
   refuses a key that is not the act's, a line that already has a quest condition, and acts that do not show lines (games,
   procedures, reading views, screens). No C++ change, no new event, no new quest.
2. **126 quests now answer the deed** (122 after lines, 60 lines hidden, 11 shown): the givers' doors, notes and boards at
   homes, the clinic, school, library, Cog, fair, hall, kiosks, beach towers, pier, sanatorium, commune and capsule houses,
   the Wave, the promenade staff, the sailing school, and 13 asked-about topics (the photographer, the keeper, the
   librarian, the kvass seller...). Lines are in the hero's or the giver's voice (ru written first, en and ja after; the
   hero's ja pronoun is 僕).
3. **Time stories wait for the deed** where a quest owns the story: commune leak and Markiz, the capsule reel and
   cassette notices, the arcade's lost engine and bond note, the coach's tournament line, the aquarium, the fair sandal,
   the lifeguard's lost sandal, the kiosk crossword and watch, store umbrella stand.
4. **Voice and clarity fixes**: journal lines that slipped into "you" or the wrong person (t1h2_watch, okafor_dx,
   un_pingpong, wave_roof, brandt notebook, t4_toivo), ja pronoun brought to 僕 in five endings; endings with a person in
   them for `cinema_night` (the projectionist) and `mineral_water` (a holidaymaker); steps that now say where
   (px_bottle chest, wave_bond bank and teller, wave_roof telescope, concert piano, okafor_dx kettle).

None of the changed keys is voiced (voice lines are `line.*` keys; these are `city.*` and `quest.*` city strings).

## Generators and checks

- `tools/city/interiors.py`: rerun after every batch; `--check` clean (the tables in the tree are its output).
- `tools/ship/cruise_talk.py --check` reports `quests.json` stale on the base too: rerunning it only moves the hand-written
  `yellow_arrow` line (the other pass's quest) below the ship block; the 14 ship quests come out byte-identical. The ship
  quests scored well (c 4-5, e 4-5) and were **left unchanged** so as not to rewrite the other pass's line; the reorder is
  an open item for whoever owns cruise_talk.
- `wall_flats.py`, `kites/town.py`, `sailing/words.py`, letters/friends/town-chat builders: `--check` clean, unchanged
  (the kite quests' words read well and were not changed).
- quest_audit: 164 quests, 0 errors, 6 warnings (unchanged: no reward on cinema_night, photo_strip, mineral_water,
  school_lesson; wfair_weekend skip-ahead). place_reach_audit 0 findings. questsim all ok (17). citysim 762 passed
  (including "a line for every hour": a `show` must never take a late-day catch-all away; rassvet_reel's was dropped for
  that reason). check_localization 11 (the known icons), check_data 1 (the known item icons), check_quest_talk 0.
  sailschool, lighthouse, photo, telescope, street, yard, kitchen, round, home sims pass. townchatsim has 1 failure
  (given-name forms, 922 of 926) that is the same on the base commit.

## For the first-hour review

Scored, not changed (city_tour, photo_strip, unit_valve, unit_herring, unit_regatta, unit_stamps, unit_picnic, unit_cats,
jam_contest, honest_weight, market_haggler, rows_walk):

- All twelve have aftermath 1: nothing in town remembers them. The same `after` section would take them in one file.
- `unit_*` follow the "I'll find out how it ended" pattern over boards whose story runs by the calendar
  (`pu_cafe_specials`, `pu_fish_tides`...): the board can finish the story before the hero does. `show`/`hide` fixes this.
- `photo_strip`: no reward, a one-step quest, ending scored 3; the booth is on the promenade but the step has no place.
- `rows_walk`: journal lines are fragments ("Live carp in the tank in the fish row."), clarity 3.
- `city_tour`: one step with six visits; the line names them all, which reads as a list; consider the steps' order.

## Open items

- **Map markers**: city quest steps have almost no `place` (21 of 551), because `map.json` has 38 coarse places and the
  town plots are not among them. A player with the map open sees no marker for most city quests; the journal lines carry
  the "where". Adding plot-level map places is a map change, not a quest polish.
- Some time stories still run without a quest (the pump-room clock in `sanatorium_guests`, the dress form's week); they
  do not contradict a quest's ending, so they were left.
- `clinic_mitten` ends saying the mittens hang round the hero's neck but gives no item.
- Quests without an after line (26 in scope): those with no act of their own to speak (un_pingpong, serp_dominoes,
  t3_left_eye, store_errand's empty bench, street_hot_day's carts, soda_round, falling_stars, rounds, job_book,
  own_supper, kitchen_recipes, kite_tree, sail_bottle, sail_knots_town, pev_summer_evening, prom_evening_card,
  library_day, library_diary, room_settle, wfair_weekend, cinema_night, mineral_water, ship_farlight).

## What to check in the engine

- A done quest's line appears in its act's rotation (`quest: "<q>.done"`), and only after the quest's done screen.
- `hide`: e.g. after commune_cat the board no longer says Markiz is missing; after t1h2_card no postcard lies by the boxes.
- `show`: e.g. the arcade board's "Sever is found!" appears only after wave_loco, at any day; before it, never.
- Topic after lines: asking the photographer about the town after city_portrait gives the new line in rotation.
