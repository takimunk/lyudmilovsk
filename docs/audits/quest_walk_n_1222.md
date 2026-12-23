# Quest walk 2026-12-22, quests p..z (agent N, round 15)

Base interact-1222-r14 (a44e7d58), branch interact-1222-r15n. Agent M has a..o, agent L the game-wide checks
(`tools/check_quest_walk.py` on interact-1222-r15l, its flat list in `docs/audits/quest_walk_1222.md`).

## How the walk was done

All 135 quests with an id from p to z (`Content/UI/quests.json`; the source of each is in the table: the hand-written
file, or `tools/city/content/<file>` merged in by `tools/city/interiors.py`). For each: what starts it, the journal
entry of every stage (written when the stage *begins*), the objectives against the engine's rules (`ULyudQuests::HandleEvent`:
skip-ahead, `no_skip`, `have` counting the pocket, `BeginStage`), the last step and what the player sees when it is done.

What a player sees at the end matters more than the journal: the quest's `quest.<id>.done` words go only into the
journal (J); on screen there is the generic "quest done" toast, the reward's item toasts and, for a quest that ends on an
act, **the line the act shows**. An act's line is taken before its `do` event is told (`FModel::Use` then
`ULyudQuests::Notify`), so a line with `"quest": "<id>.<stage>"` is shown exactly at the step that ends the quest. The act's
everyday lines get `"quest": "!<id>.<stage>"`: while the quest waits there, only its ending line holds; before and
after, the act is as it was. That is the one pattern used for every ending below (existing line conditions,
`LINE_CONDS` in interiors.py, `FLine::Quest` in CityThingsModel.h; no code).

Kinds found:

* **The ending act's line is random.** The act rotates its lines, and the one that tells the ending was one of several
  or came only after N days (rcb_socks' sock after day 3, store_umbrella's announcement after day 10), or the weekday's
  line contradicts the ending (t3_bowl's "the shelf is empty" on a Monday, t3_fifth's weekday scrimmage "we lost 6 to 10").
* **A hand-over act counted before the thing was found.** `have X` + `do <deliver>` in one stage: the `do` done first
  counts, and the quest ends wherever X later comes to hand (rcb_mitten). Split into two stages, the find `no_skip`.
* **Journal entries a step early.** wfair_weekend's entries described their own step as done when the stage began.
* **A mini-game's act lines are never shown.** t3_court is `like: basketball` and inherits its game: only the game's
  result lines are shown (t3_court.1-6 are dead text, left as found). The ending goes on the game's result lines.
* **Hand-overs to staff end on the staff's everyday talk** ("Come in, don't stand in the doorway"): six of them.

## Table

Status: ok / fault fixed / ending improved / left (why). "answered by" is L's `ending_responses` on this tree (an "act line"
there is any line of the last act, so it does not tell an ending line from an everyday one).

| quest | source | stages | last step | answered by | status | note |
|---|---|---|---|---|---|---|
| soda | Content/UI/quests.json (hand) | 1 | use drink_* | remark | ok | the first soda; a remark answers it |
| waxwing | Content/UI/quests.json (hand) | 7 | bird_call Waxwing.Sorokin_oleg | later line, letter, next quest | ok | read: first hint, last step and its answer, the ending; the suites pass |
| waxwing_after | Content/UI/quests.json (hand) | 1 | talk Sorokin_oleg | line, next quest, remark, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| window_feeder | Content/UI/quests.json (hand) | 4 | talk Kimura_dasha | later line, letter, line, remark, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| painter_views | Content/UI/quests.json (hand) | 3 | talk Nishimura_aya | later line, letter, line, next quest, remark, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| sparrow_hello | Content/UI/quests.json (hand) | 4 | talk Kid_girl | later line, line, remark, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| soda_science | Content/UI/quests.json (hand) | 3 | talk Zotova_galina | later line, letter, line, remark, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| tent_neighbours | Content/UI/quests.json (hand) | 3 | talk Khuazhev_aslan | later line, line, remark, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| town_road | Content/UI/quests.json (hand) | 7 | get bread_* | remark | ok | the first bread in town; a remark answers it |
| tq_saturn | Content/UI/quests.json (hand) | 3 | talk Kid_boy | later line, line, remark, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| tq_reel | Content/UI/quests.json (hand) | 3 | bring ticket_stub@Korneev_ivan | later line, line, next quest, remark, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| tq_request | Content/UI/quests.json (hand) | 4 | talk Streamer | later line, line, remark, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| tq_round | Content/UI/quests.json (hand) | 3 | talk Guy_a | later line, line, remark, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| tq_quote | Content/UI/quests.json (hand) | 4 | talk Orlova_tanya | later line, line, remark, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| tq_square | Content/UI/quests.json (hand) | 4 | talk Clerk | later line, line, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| tq_card | Content/UI/quests.json (hand) | 3 | talk Nao | later line, line, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| tq_lullaby | Content/UI/quests.json (hand) | 3 | talk Girl_a | later line, line, remark, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| tq_water | Content/UI/quests.json (hand) | 3 | bring water@Guy_b | later line, line, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| tq_log | Content/UI/quests.json (hand) | 3 | talk Zotov_lev | later line, line, next quest, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| tq2_whiteear | Content/UI/quests.json (hand) | 4 | talk Owner | later line, line, next quest, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| tq2_jam | Content/UI/quests.json (hand) | 2 | bring jam_strawberry@Owner | later line, line, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| tq2_plant | Content/UI/quests.json (hand) | 2 | do myroom_water + do myroom_put | later line, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| tq2_ukha | Content/UI/quests.json (hand) | 2 | bring dish_ukha@Lange_pyotr | later line, line, next quest, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| tq2_fortune | Content/UI/quests.json (hand) | 4 | bring seashell@Streamer | later line, line, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| tq2_chess | Content/UI/quests.json (hand) | 3 | talk Zotov_lev | later line, line, remark, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| tq2_science | Content/UI/quests.json (hand) | 3 | do telescope | act line, later line, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| tq3_whistle | Content/UI/quests.json (hand) | 3 | bring keeper_whistle@t_kovalenko_tyler | later line, line, next quest, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| tq3_milk | Content/UI/quests.json (hand) | 3 | talk t_hoffmann_nour | later line, line, next quest, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| tq3_pension | Content/UI/quests.json (hand) | 4 | talk t_patel_sachiko | later line, line, next quest, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| tq3_flag | Content/UI/quests.json (hand) | 3 | talk t_hernandez_lyudmila | later line, line, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| tq3_clock | Content/UI/quests.json (hand) | 3 | talk t_solberg_ingvild | later line, line, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| tq3_referee | Content/UI/quests.json (hand) | 3 | talk t_choi_haoran | later line, line, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| tq3_number | Content/UI/quests.json (hand) | 3 | talk t_bondarenko_isla | later line, line, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| sorokin_falcon | Content/UI/quests.json (hand) | 3 | talk Sorokin_oleg | later line, line, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| ship_voyage | tools/ship/cruise_talk.py | 5 | cruise_event ashore | later line, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| ship_cat | tools/ship/cruise_talk.py | 5 | talk Ship_zoya | later line, line, next quest, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| ship_telegram | tools/ship/cruise_talk.py | 4 | talk Ship_lev | later line, line, next quest, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| ship_sharp | tools/ship/cruise_talk.py | 2 | card_sharp_caught ship_albert | next quest | left | a choice point by design: the poker table's scene, then two quests (tell Givi or speak to Albert) carry the ending; L lists it flat |
| ship_sharp_word | tools/ship/cruise_talk.py | 1 | talk Ship_albert | later line, line, next quest | ok | read: first hint, last step and its answer, the ending; the suites pass |
| ship_sharp_report | tools/ship/cruise_talk.py | 1 | talk Ship_givi | later line, line, next quest, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| ship_pilot | tools/ship/cruise_talk.py | 2 | talk Ship_vera | later line, line, next quest, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| ship_waltz | tools/ship/cruise_talk.py | 5 | talk Ship_misha | later line, line, next quest, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| ship_watch | tools/ship/cruise_talk.py | 3 | talk Ship_vitya | later line, line, next quest, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| ship_diesel | tools/ship/cruise_talk.py | 4 | bring handkerchief@Ship_einar | later line, line, next quest, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| ship_birds | tools/ship/cruise_talk.py | 5 | talk Ship_haruto | later line, line, next quest, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| ship_games | tools/ship/cruise_talk.py | 3 | talk Ship_rimma | line, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| ship_key | tools/ship/cruise_talk.py | 3 | bring find_key@Ship_senya | later line, line, next quest, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| ship_captain | tools/ship/cruise_talk.py | 3 | talk Ship_gromov | later line, line, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| yellow_arrow | Content/UI/quests.json (hand) | 1 | yellow_arrow ride | reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| photo_strip | quests.json | 1 | do photo_booth | act line, reward | ending improved | the strip and the photographer's roll of film (photo_film reward); was flat (L's list, quest_audit 'no reward') |
| store_errand | quests.json | 2 | do riser_errand_bench + have kefir + have bread_loaf | reward | ok | the bench outside the Stepped House; the bag vanishes in the journal, 30 r. |
| school_lesson | quests.json | 2 | do blackboard | act line, reward | ending improved | the teacher's B and a squared exercise book (notebook reward); was flat (L's list, quest_audit 'no reward'). Any blackboard counts, as before |
| prom_evening_card | x_card_quests.json | 3 | have postcard + do myroom_place | reward | left | the pin stage counts any thing pinned at home (do myroom_place) with a postcard in the pocket, in either order: harmless, the toast and badge follow |
| soda_three_kopecks | x_cart_quests.json | 2 | ask news.soda.done | line, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| topi_plates | x_edge_quests.json | 2 | ask library.topi.done | line, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| sea_hatch | x_edge_quests.json | 2 | ask lifeguard.hatch.done | line, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| ship_farlight | x_farlight.json | 5 | ask farlight.answer | line, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| rassvet_reel | x_p_club2.json | 4 | do cinema_reel | act gives, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| rows_walk | x_p_market.json | 4 | do mk_bone | act gives, reward | ok | the bowl for Zhuk by days; the butcher's 30 r. reward |
| px_maria | x_p_pier.json | 3 | do keeper_signal | act line, reward | ok | the signal lamp's three flashes answered |
| px_tea | x_p_pier.json | 3 | do keeper_cat | act line, reward | ending improved | the cat approves and the keepers' note is under the cups, as the journal says |
| px_bottle | x_p_pier.json | 4 | win px_morse | act line, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| px_evening | x_p_pier.json | 4 | do px_lantern | act line, reward | ok | the lantern's lines carry the keepers' envelope and pay |
| riser_sun_button | x_p_riser.json | 3 | do aoki_sew | act line, reward | ok | the sewing machine pays with an envelope line |
| sanatorium_guests | x_p_sanatorium.json | 4 | do piano | act line, reward | left | ends on any piano (do piano): a line about the notebook would show at the club's piano too |
| sanatorium_regime | x_p_sanatorium.json | 4 | do garden_read | act line, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| sanatorium_cure | x_p_sanatorium.json | 4 | do sanatorium_quiet | act line, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| sanatorium_springs | x_p_sanatorium.json | 4 | do sanatorium_watering | act line, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| sanatorium_course | x_p_sanatorium.json | 8 | ask sand.discharge | line, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| school_bag | x_p_school.json | 3 | do gym_bag_search | act line, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| school_concert | x_p_school.json | 3 | do school_recital | act line, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| school_break | x_p_school.json | 2 | win school_break_checkers | act line, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| school_hamster | x_p_school.json | 4 | do school_water_plants | act gives, reward | ok | the watering lines name the hamster's keeper; cookies reward |
| school_rounds | x_p_school.json | 4 | win school_gym_vault | act line, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| serp_dominoes | x_p_serpentine.json | 1 | win sp_dominoes | act line, reward | ok | a won game (result line) and candy |
| store_umbrella | x_p_store.json | 3 | do ps_lost_mic | act line, reward | fault fixed, ending improved | the announcement only came after day 10, in turn with two others: now the microphone says it while the quest waits for it |
| store_fitting | x_p_store.json | 2 | do ps_booth | act line, reward | ok | the listening booth; 30 r. |
| t1h2_card | x_p_t1h2.json | 3 | do t1h2_postcards | act line, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| t1h2_watch | x_p_t1h2.json | 2 | do t1h2_bell | act gives, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| t1h5_express | x_p_t1h5.json | 2 | do t1h5_trainlog | act line, reward | ok | the train log has the hero's own entry ('did' line) |
| t3_canyon | x_p_t3h2.json | 3 | do t3_swap | act gives, reward | ok | the swap shelf; candy reward |
| t3_tomato | x_p_t3h2.json | 2 | have tomatoes + do t3_d304 | act line, reward | ending improved | Akosua takes the tomato: at her door 18-9, on the entrance bench by day (where her door's lines say she is) |
| t3_left_eye | x_p_t3sport.json | 2 | ask cog.bf.pingpong | line, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| t3_fifth | x_p_t3sport.json | 3 | do t3_court | act line, reward | fault fixed, ending improved | the court is basketball's mini-game: its own lines were never shown (pre-existing dead lines t3_court.1-6, left); the court has the same game with the fifth's result line while the quest waits |
| t3_bowl | x_p_t3sport.json | 4 | do t3_ware | act line, reward | fault fixed, ending improved | the shelf's weekday line ('empty' on a Monday) ended the quest: while it waits, the shelf shows bowl No. 7 |
| t4_toivo | x_p_t4h1.json | 3 | do t4_azulejo + do t4_d103 | act line, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| rcb_socks | x_p_t4h2.json | 3 | do rcb_lost_box | act line, reward | fault fixed, ending improved | the box gave the sock only after day 3 and in turn with two other lines, yet any look ended the quest: now the box shows the sock while the quest waits for it (and only then) |
| rcb_roof | x_p_t4h2.json | 3 | do rcb_tea + have seeds | act line, reward | ok | the roof tea's evening line has Vitya; note: it says the red sock has its pair whether or not rcb_socks is done (left) |
| rcb_sheet | x_p_t4h2.json | 4 | do rcb_fold | act line, reward | ending improved | the fold now shows Nina Pavlovna's word and the biscuits from the journal |
| rcb_mitten | x_p_t4h2.json | 3 | do rcb_l2_whose | act line, reward | fault fixed, ending improved | reading the slip before the mitten was found counted, so the quest ended wherever a mitten came to hand: find (no_skip) and bring are two stages; the slip shows the pair laid together |
| un_pingpong | x_p_unite.json | 1 | win un_pingpong | act line, reward | ok | a won game (result line) and candy |
| un_parcel | x_p_unite.json | 3 | do un_t_parcel | act line, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| wave_loco | x_p_wave.json | 4 | do toys_loco_depot | act line, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| wave_bond | x_p_wave.json | 3 | do savings_bank | act line, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| wave_record | x_p_wave.json | 3 | win wave_shoot | act line, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| wave_roof | x_p_wave.json | 3 | do wave_roof_town | act line, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| wave_shops | x_p_wave.json | 4 | do wave_salon_styles | act line, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| wave_net | x_p_wave.json | 3 | do wave_mv_pipe | act line, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| wave_catch | x_p_wave.json | 3 | do wave_rh_pipe | act line, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| prom_good_news | x_prom_quests.json | 3 | do haircut | act line, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| prom_double_cream | x_prom_quests.json | 3 | do pu_dumpling_chat | act line, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| prom_recount | x_prom_quests.json | 2 | have dried_fish + do pu_beer_chat | act line, reward | ending improved | the bartender chalks the return match and pours the Baikal |
| prom_postcard | x_prom_quests.json | 2 | have postcard + do pu_souvenir_chat | act line, reward | ending improved | the owner stands the card on the rack |
| pev_summer_evening | x_promenade_eve.json | 3 | stamp pev_evening/lighthouse | reward, stamp | ok | read: first hint, last step and its answer, the ending; the suites pass |
| rounds | x_rounds.json | 3 | round_done t1 + round_done t2 + round_done t3 + round_done t4 | reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| sail_brave | x_sailing_quests.json | 2 | have lucky_whistle + do sail_coach_desk | act line, reward | ending improved | the coach hangs the whistle on the little one's neck (was 'Come in, don't stand in the doorway') |
| sail_bottle | x_sailing_quests.json | 2 | have bottle_letter + do sail_logbook | act line, reward | left | ends at the school's logbook, which opens a reading text (no line to show): the bosun's answer stays in the journal |
| sail_lost_mark | x_sailing_quests.json | 2 | have race_mark + do sail_carry | act line, reward | ending improved | the bosun pumps up and patches the mark, any season (the carry lines are seasonal chores) |
| sail_bosun_boat | x_sailing_quests.json | 2 | do sail_old_hull | act line, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| sail_emblem | x_sailing_quests.json | 2 | do sail_logbook | act line, reward | left | as sail_bottle (the logbook is a reading text) |
| sail_knots_town | x_sailing_quests.json | 2 | win sail_knot | act line, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| sail_dry_kit | x_sailing_quests.json | 2 | do sail_hire | act line, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| sail_theory | x_sailing_quests.json | 2 | do sail_blackboard + do sail_coach_desk | act line, reward | ok | ends at the coach's desk or the blackboard; the coach's desk's ending line is sail_brave's (one quest per act) |
| yard_seasons | x_season_quests.json | 3 | do street_rake | act gives, reward | left | begins at the first paper taken (October) and waits for the third Saturday of April by design; the journal says so |
| room_settle | x_small_quests.json | 3 | do record_player + do myroom_switch | act line, reward | left | the last stage is two acts in any order (record player, lamp): no single moment to put a line on |
| soda_round | x_small_quests.json | 3 | do pev_light | act line, reward | left | ends on the promenade's evening light, whose lines give pev_summer_evening's stamps: gating them would block that quest |
| street_hot_day | x_small_quests.json | 3 | do street_dominoes | act gives, reward | left | ends on the yard's dominoes game: its result lines are the game's own; the journal tells the husband's nod |
| unit_valve | x_w1_units.json | 3 | do pu_cafe_chat | act line, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| unit_herring | x_w1_units.json | 3 | do pu_fish_chat + have bait_shrimp | act line, reward | ending improved | the fishmonger threads the shrimp: 'silence matters more' |
| unit_regatta | x_w1_units.json | 3 | do pu_rental_chat | act line, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| unit_stamps | x_w1_units.json | 4 | do pu_photo_stamp | act gives, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| unit_picnic | x_w1_units.json | 4 | do pu_photo_cutout + have bread_loaf + have kefir | act line, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| unit_cats | x_w1_units.json | 3 | do pu_pasty_treaty | act line, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| wf_clocks | x_wall_flats.json | 3 | bring brass_screws@t_zhuravlev_bence | later line, line, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| wf_bosun | x_wall_flats.json | 3 | bring rubber_ball@t_hrytsenko_tigran | later line, line, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| wf_doctor | x_wall_flats.json | 3 | bring notebook@t_szabo_laszlo | later line, line, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| wf_toys | x_wall_flats.json | 3 | bring buttons_card@t_amada_alesya | later line, line, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| wf_photo | x_wall_flats.json | 3 | bring magazine_travel@t_owusu_taras | later line, line, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| wf_fisher | x_wall_flats.json | 3 | bring lure_spoon@t_bautista_giuseppe | later line, line, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| wf_writer | x_wall_flats.json | 3 | bring daily_paper@t_virtanen_aino | later line, line, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| wf_piano | x_wall_flats.json | 3 | bring candy@t_haile_maarja | later line, line, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| wf_coder | x_wall_flats.json | 3 | bring magazine_science@t_lefebvre_kaveh | later line, line, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| wf_keeper | x_wall_flats.json | 3 | bring bird_feed@t_kobayashi_zeynep | later line, line, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |
| wfair_weekend | x_wfair.json | 4 | stamp wfair/lights | reward, stamp | fault fixed | the four journal entries were written as their own step done ('The ticket is in my pocket' before buying it): each now says the step to come. quest_audit's two skip-ahead warnings left: the ride and the stall need the ticket and the money anyway |
| wfair_photos | x_wfair.json | 2 | ask wfair.cash.photos.done | line, reward | ok | read: first hint, last step and its answer, the ending; the suites pass |

Counts: 135 walked; 6 faults fixed (rcb_socks, rcb_mitten, store_umbrella, t3_bowl, t3_fifth, wfair_weekend); 15
endings given a moment of their own (the six with faults but wfair_weekend, plus rcb_sheet, px_tea, sail_brave,
sail_lost_mark, prom_recount, prom_postcard, unit_herring, t3_tomato, photo_strip, school_lesson); 9 left with a reason;
the rest ok.

## For whoever merges with L's branch

`tools/check_quest_walk_allow.json` (interact-1222-r15l) lists `flat photo_strip` and `flat school_lesson`: both have a
reward and an ending line now, so L's check calls those two lines stale. Delete them when the branches meet
(checked by running L's script on this tree: then 9 flat, none of them N's but ship_sharp, which is left by design).

Not ours, seen on the way: `tools/sailing/sailing.py --check` says `Content/City/sailing.json` is stale on the base
already (a44e7d58), with or without these commits.

## Checks run

`tools/city/interiors.py --check` (and a rerun leaves the tree clean), `tools/city/quest_audit.py` (0 errors; 4 warnings,
was 6: photo_strip and school_lesson have rewards now), `tools/questsim/run.sh` (17 ok), `tools/check_event_wiring.py`,
`tools/check_quest_talk.py`, `tools/daylog/run.sh`, `tools/check_localization.py`, `tools/check_unused_lines.py`,
`tools/citysim/run.sh` (925 passed: a line at every quarter hour in every weather still holds), L's
`check_quest_walk.py` run on this tree.

## Must be seen in the engine

Each ending: take the quest to its last stage (developer mode F7, the quest's stage jump, which teleports to the thing),
press E on the thing, and the line below must be on the page, with the quest-done toast and the reward's item toast.
After the quest, E on the same thing again shows its everyday lines.

| quest | where, what to press | should show |
|---|---|---|
| rcb_socks | Ribbon Block laundry, the Lost Property box | the red sock with the darn (city.rcb.lost_box.3); before the box stage, only the buttons and the bobble hat |
| rcb_mitten | glass stair, second landing: mittens, then get a lost_mitten (lost and found or the crows), then the "Whose?" slip | reading the slip before the mitten no longer ends the quest; with it, city.rcb.slip.pair. Old save on the old stage "pair" with the slip already read: the pair stage now needs only the mitten, then the slip again |
| rcb_sheet | the laundry table after the roof | Nina Pavlovna's word (city.rcb.fold.sheet) |
| store_umbrella | department store, the lost and found's microphone (cashier on shift) | the announcement for Lidiya Sergeyevna on any day, not only after day 10 |
| t3_bowl | sports centre, the ware shelf, any weekday | bowl No. 7 (city.t3.t3_ware.mine), not the weekday's line |
| t3_fifth | sports centre, the court game, win or lose | the fifth's match as the result line (city.t3.t3_court.fifth); after the quest, basketball's own result lines |
| px_tea | lighthouse, the cat's basket | the saucer, the slow blink, the note under the cups |
| sail_brave | yacht school classroom, the coach's desk (coach on shift) | the whistle round Petka's neck, the gulls rising |
| sail_lost_mark | the boat hall, carry (bosun on shift), any month | the mark patched (not the seasonal chore line) |
| prom_recount | the beer bar on the promenade, from 14:00 | the bartender chalks the return match |
| prom_postcard | the souvenir shop | the card on the rack between Yalta and Baikal |
| unit_herring | the fish shop on the promenade | the fishmonger threads the shrimp |
| t3_tomato | Akosua's door 3-04 at 19:00 and at 12:00 | at her door in the evening; met on the entrance bench by day |
| photo_strip | the promenade's photo studio (20 r.) | the strip and the roll of film (+1 photo_film) |
| school_lesson | school on a weekday: a desk, then the blackboard | the teacher's B and the exercise book (+1 notebook) |
| wfair_weekend | the fair's poster, J | the first entry tells to buy a ticket; each later one the next step |

Doubts: the staff acts (coach, bosun, bartender, seller, fishmonger, cashier) run only with their staff on shift, as
before; whether a staff act with topics shows the act's line or the topic chooser first on E was not seen here (the
lines were the endings' place before too). Akosua's day line assumes she is at the entrance bench 9-18, as her door's
lines say; her real schedule was not simulated.
