# Quest walk, ids a..o (Round 15, agent M), 2026-12-23

Base interact-1222-r14 (a44e7d58), branch interact-1222-r15m. Agent N walks p..z; agent L's game-wide checks and the flat
list are docs/audits/quest_walk_1222.md on interact-1222-r15l.

How each quest was walked: its stages, objectives and rewards in Content/UI/quests.json, the source (the hand-written
quests.json or a tools/city/content/*.json "quests" section), every journal entry, objective and ending in ru/en/ja, the
acts its `do` steps name (hours, days, staff, needs_item, daily, lines), the people it names (npc_dialogue.txt, townsfolk.json),
taking it, steps before it is taken and out of order (by the engine's rules: questsim's engine.py), a save in the middle,
a missed hour/day/season, and the ending. 119 quests.

## Findings by kind

1. **The last thing to touch ends the story before its middle** (28 quests fixed). In a side quest of only `do`/`win`/`visit`
   steps, a later step done early finishes the stages before it (docs/quests.md). Where the last act stands beside the first
   (Nora's chart by her desk, Holm's log on his kitchen table, the newspaper kiosk's passport stamp, the lost-and-found box in
   the same cabin...) one curious E finished the quest at once, and its ending told of a step that never happened. Fix: `no_skip`
   on the step the ending depends on (one key each; the relay of kiosk_circuit on every stage). A step done early is ignored
   and done again when its stage comes. Not done where the last act is far from the rest, is a win, or where the ending holds
   either way (rows "left"/"ok"). Candidate for an automatic check (agent L): a do-only side quest whose last act's plot is the
   first act's plot and with no `no_skip` before the last stage.
2. **A `have` and a `do` in one stage** (home_pemberton): looking at Bosun first and buying the mealworms later finished the
   quest at the market, the mealworms still in the pocket. Split into a no_skip buying stage and a feeding stage. The same shape
   stands in honest_weight (left: the scales are any purchase's) and in several p..z quests (for N: tq_reel, tq3_referee,
   store_errand, prom_evening_card, t3_tomato, rcb_roof, rcb_mitten, prom_recount, prom_postcard rack, sail_brave, sail_bottle,
   sail_lost_mark, unit_herring, unit_picnic: a stage of `have X` + `do Y` where Y's act has no `needs_item X`).
3. **The diary wrote the wrong thing or nothing** for the last step: observe meteor/satellite/shower/conjunction (naked eye)
   wrote "looked through a telescope"; Ilmar's and Gunnar's sets (`~radio`) wrote the broadcast radio's old songs; t1h4_dx,
   cap3_tune and the pump room wrote nothing. Three topics (`night_sky`, `ham`, `pump_room`), daysim checks where they land.
4. **The hero's voice**: home_okafor_dx's description and ending said "you" in all three languages; every journal entry is first
   person.
5. **The last act said an everyday line at the ending** (home_pemberton, home_okafor_dx, capsule_qsl): the act's other lines now
   carry `"quest": "!<quest>.<last stage>"` and one line `"quest": "<quest>.<last stage>"` is the only one that holds at that
   stage, so the finishing E says the moment (act lines take the "quest" condition like topics; the line is picked before the
   quest hears the `do`).

## Flat endings (agent L's list for a..o, and the next flattest)

L's list (check_quest_walk.py, branch r15l) had for a..o: awakening, fest_city_day, fest_perseids, fest_sail_closing,
fest_sail_opening, fest_sun_day, maru_walk, mineral_water. All eight have a moment now (run against this tree: 3 flat left,
all p..z). **When r15l and r15m meet: delete these eight lines from tools/check_quest_walk_allow.json** (they are stale here;
the check file is not on this branch).

| quest | its moment now | system |
|---|---|---|
| awakening | Nao at the club door: "From up there the town looks as if it's been waiting for someone" | remark (done) + diary |
| fest_perseids | Tyoma slept through it, saw three in his sleep | remark + diary |
| fest_sun_day | Vera looked through a floppy disk, a green spot on her code | remark + diary |
| fest_city_day | Nao waves back at the parade, on purpose now | remark + diary |
| fest_sail_opening | Stas will join the Luch next year, like every year | remark + diary |
| fest_sail_closing | Timur: boats at least smell of the sea | remark + diary |
| mineral_water | the owner smells the spring on the hero; the pump room's own diary topic | remark + diary topic |
| maru_walk | the owner: Maru lies nose to the alley when she waits for someone | owner's done talk |
| lab_games | the owner: Night Watch was left on his machines, the regulars stop at the first ending | owner's done talk |
| birds | the owner heard the pigeons go quiet and coo | owner's done talk |
| falling_stars | its own diary topic (was the telescope's) | diary |
| capsule_qsl | the answering card pinned into the empty place; diary `ham` | act line at the last stage + diary |
| home_okafor_dx | the contact written into Gunnar's log in ink; diary `ham` | act line at the last stage + diary |
| home_pemberton | the catfish takes the pinch, Dariush slaps his knee | act line at the last stage |
| alley_feeder | Artūrs asks after the blue tit | resident's done talk |
| grandpa_portrait | Klaus: a likeness of a man who dislikes being photographed | resident's done talk |

## Quest by quest

| quest | source | verdict |
|---|---|---|
| awakening | Content/UI/quests.json (hand) | ending improved: Nao at the club door, on the way back (owner_supper's first stage), on the town seen from the cable car, with a diary line (remark `nao_town_was_waiting`) |
| birds | Content/UI/quests.json (hand) | ending improved: the owner's after-talk (`owner.birds_after.1`); it already had Nao's and Sonya's remarks |
| explore | Content/UI/quests.json (hand) | ok |
| evening_paper | Content/UI/quests.json (hand) | ok |
| crow_gift | Content/UI/quests.json (hand) | ok |
| fisherman_cheese | Content/UI/quests.json (hand) | ok |
| magpie_key | Content/UI/quests.json (hand) | ok |
| first_catch | Content/UI/quests.json (hand) | ok |
| maru_walk | Content/UI/quests.json (hand) | ending improved: the owner's after-talk on Maru waiting nose to the alley (`owner.maru_after.1`) |
| hot_corn | Content/UI/quests.json (hand) | ok |
| lab_lunch | Content/UI/quests.json (hand) | ok |
| night_signal | Content/UI/quests.json (hand) | ok |
| owner_supper | Content/UI/quests.json (hand) | ok |
| lab_duty | Content/UI/quests.json (hand) | ok (aton_* from the C++ terminal; the order is the mail's) |
| lab_games | Content/UI/quests.json (hand) | ending improved: the owner's after-talk on Night Watch, left on his machines by the lab (`owner.night_watch_after.1`) |
| overdue_journal | Content/UI/quests.json (hand) | ok |
| autumn_count | Content/UI/quests.json (hand) | ok |
| lighthouse_paraffin | Content/UI/quests.json (hand) | ok |
| kite_lesson | Content/UI/quests.json (hand) | ok |
| kite_poplar | Content/UI/quests.json (hand) | ok |
| kite_eight | Content/UI/quests.json (hand) | ok |
| fest_sea_festival | Content/UI/quests.json (hand) | ok |
| fest_lantern_night | Content/UI/quests.json (hand) | ok |
| fest_maslenitsa | Content/UI/quests.json (hand) | ok |
| fest_midsummer | Content/UI/quests.json (hand) | ok |
| fest_new_year | Content/UI/quests.json (hand) | ok |
| fest_perseids | Content/UI/quests.json (hand) | ending improved: Tyoma slept through it and saw three in his sleep (remark + diary line) |
| fest_lunar_new_year | Content/UI/quests.json (hand) | ok |
| fest_holi | Content/UI/quests.json (hand) | ok |
| fest_tanabata | Content/UI/quests.json (hand) | ok |
| fest_toro_nagashi | Content/UI/quests.json (hand) | ok |
| fest_mid_autumn | Content/UI/quests.json (hand) | ok |
| fest_sun_day | Content/UI/quests.json (hand) | ending improved: Vera's green spot from the big sun (remark + diary line) |
| fest_city_day | Content/UI/quests.json (hand) | ending improved: Nao waves back at the parade every year (remark + diary line) |
| nh_science_day | Content/UI/quests.json (hand) | ok |
| nh_old_new_year | Content/UI/quests.json (hand) | ok |
| nh_neptune_day | Content/UI/quests.json (hand) | ok |
| aya_coast | Content/UI/quests.json (hand) | ok |
| lange_mouth | Content/UI/quests.json (hand) | ok |
| fest_sail_opening | Content/UI/quests.json (hand) | ending improved: Stas will join the Luch next year, as every year (remark + diary line) |
| fest_sail_closing | Content/UI/quests.json (hand) | ending improved: Timur on boats that smell of the sea (remark + diary line) |
| city_tour | tools/city/content/quests.json | ok |
| library_day | tools/city/content/quests.json | ok |
| cinema_night | tools/city/content/quests.json | ok, not flat: the film itself (screen show, films/ stamp, ticket stub, diary `film`), the act's lines |
| first_chess | tools/city/content/quests.json | ok |
| checkup | tools/city/content/quests.json | ok (doctor weekdays till five, as the log says) |
| mineral_water | tools/city/content/quests.json | ending improved: the owner smells the spring on the hero (remark + diary line); the pump room now writes its own diary topic (`pump_room`): it wrote nothing |
| home_holm | tools/city/content/quests.json | fault fixed: the last step, in reach from the start, ended the quest before the step its ending tells of (no_skip on `radio`) |
| home_okada | tools/city/content/quests.json | fault fixed: the last step, in reach from the start, ended the quest before the step its ending tells of (no_skip on `wall`) |
| home_singh | tools/city/content/quests.json | ending improved (diary): Ilmar's and Gunnar's sets wrote the broadcast radio's "old songs" line; now `ham` |
| home_kravets | tools/city/content/quests.json | fault fixed: the last step, in reach from the start, ended the quest before the step its ending tells of (no_skip on `tides`) |
| home_okafor | tools/city/content/quests.json | fault fixed: the last step, in reach from the start, ended the quest before the step its ending tells of (no_skip on `cafe`) |
| home_tadesse | tools/city/content/quests.json | ok (the fish and the paintings are one room; either order tells the same) |
| home_okonkwo | tools/city/content/quests.json | ok (the last step is at the promenade barber's, far from the studio) |
| home_santos | tools/city/content/quests.json | fault fixed: the last step, in reach from the start, ended the quest before the step its ending tells of (no_skip on `venus`) |
| home_girma | tools/city/content/quests.json | fault fixed: the last step, in reach from the start, ended the quest before the step its ending tells of (no_skip on `scope`) |
| home_aoki | tools/city/content/quests.json | ok (the last step is at the Rassvet's window) |
| city_portrait | tools/city/content/photo.json | ok |
| grandpa_portrait | tools/city/content/photo.json | ending improved: Klaus Liepa's after-talk on the print |
| old_pier | tools/city/content/photo.json | ok |
| maru_wall | tools/city/content/photo.json | ok |
| amber_shore | tools/city/content/x_beach.json | ok (amber after a storm: waits for the next storm) |
| capsule_qsl | tools/city/content/x_capsule_r3.json | fault fixed + ending improved: the wall before the tuning ended it (no_skip on `tune`); the last E pins the answering card (a line of its own at that stage); diary topic `ham` for the tuning |
| kvass_plombir | tools/city/content/x_cart_quests.json | ok (hot days only; the barrel and cart wait for the next hot day) |
| commune_cloud | tools/city/content/x_commune.json | ok (the TV evening is the ending) |
| commune_cat | tools/city/content/x_commune.json | ok |
| commune_charter | tools/city/content/x_commune.json | ok (samovar once a day) |
| dnc_white_dance | tools/city/content/x_dances.json | ok (talks at the bar are asks: no skip over the ladies' choice at 22-23) |
| job_book | tools/city/content/x_jobs.json | ok (six jobs in any order is the quest) |
| own_supper | tools/city/content/x_kitchen.json | ok (the cook's apron is words only: no apron item) |
| kitchen_recipes | tools/city/content/x_kitchen_recipes.json | ok (the cook's tell topic answers with two lines and a loaf) |
| kite_tree | tools/city/content/x_kites.json | ok |
| home_hargreaves | tools/city/content/x_p_bridgehouse.json | fault fixed: the last step, in reach from the start, ended the quest before the step its ending tells of (no_skip on `wind`) |
| cafe_kefir | tools/city/content/x_p_cafe.json | ok (kefir asked for twice: the topic is offered at the bring stage, the bottle still in the pocket) |
| cafe_kesha | tools/city/content/x_p_cafe.json | ok |
| cafe_guest | tools/city/content/x_p_cafe.json | ok |
| capsule_reel | tools/city/content/x_p_capsule.json | fault fixed: the last step, in reach from the start, ended the quest before the step its ending tells of (no_skip on `reel`) |
| clinic_fish | tools/city/content/x_p_clinic.json | ok (the jar stage asks for the water again: needs_item does not take it, so it is still in the pocket unless drunk) |
| clinic_ticket | tools/city/content/x_p_clinic.json | ok |
| clinic_sharp | tools/city/content/x_p_clinic.json | ok (three wins) |
| clinic_card_book | tools/city/content/x_p_clinic.json | left: the registry card (last) could be opened first; its stamps are the acts' own, so the card's lines show what is there |
| clinic_mitten | tools/city/content/x_p_clinic.json | ok (the last step is a win: the ending is the win) |
| chess_ladder | tools/city/content/x_p_club2.json | ok (Lev Markovich is the ladder's top at the Rassvet) |
| cog_clock | tools/city/content/x_p_club3.json | fault fixed: the last step, in reach from the start, ended the quest before the step its ending tells of (no_skip on `find`) |
| cog_reader | tools/city/content/x_p_club3.json | ok |
| fair_record | tools/city/content/x_p_fair.json | left: the photo at the tripod (daily) is in reach before the hit; no_skip would make a pose taken early wait a day; the print's ending holds either way |
| fair_sandal | tools/city/content/x_p_fair.json | fault fixed: the last step, in reach from the start, ended the quest before the step its ending tells of (no_skip on `find`) |
| fair_prize_run | tools/city/content/x_p_fair.json | fault fixed: the last step, in reach from the start, ended the quest before the step its ending tells of (no_skip on `ring`) (the duck was given for a look at the stand) |
| hall_premiere | tools/city/content/x_p_hall.json | fault fixed: the last step, in reach from the start, ended the quest before the step its ending tells of (no_skip on `props`) |
| hall_dance_night | tools/city/content/x_p_hall.json | ok |
| hall_audition | tools/city/content/x_p_hall.json | ok (the trial is a win; the stub board after) |
| kiosk_crossword | tools/city/content/x_p_kiosk.json | ok |
| kiosk_watch | tools/city/content/x_p_kiosk.json | fault fixed: the last step, in reach from the start, ended the quest before the step its ending tells of (no_skip on `notice`) |
| kiosk_circuit | tools/city/content/x_p_kiosk.json | fault fixed: the newspaper kiosk's stamp (the commonest kiosk) finished the four-stamp passport at once; every stage of the relay is no_skip |
| library_chess_note | tools/city/content/x_p_library.json | ok |
| library_1968 | tools/city/content/x_p_library.json | ok (Tuesday tea: the kettle's rule is days tue; a missed Tuesday waits a week, as the log says) |
| library_diary | tools/city/content/x_p_library.json | ok (story hour: rule sat,sun 11-13, as the log says) |
| lifeguard_sandal | tools/city/content/x_p_lifeguard.json | fault fixed: the last step, in reach from the start, ended the quest before the step its ending tells of (no_skip on `call`) |
| lifeguard_thesis | tools/city/content/x_p_lifeguard.json | left: the deck chair (last) is likely sat in first and ends it; its ending is a thought in a deck chair, harmless |
| lifeguard_rounds | tools/city/content/x_p_lifeguard.json | ok (two towers apart; a read text at the end) |
| jam_contest | tools/city/content/x_p_market.json | fault fixed: the last step, in reach from the start, ended the quest before the step its ending tells of (no_skip on `taste`); the tasting is Fri-Sun 11-16, so a weekday visit waits for Friday (said in the desc) |
| honest_weight | tools/city/content/x_p_market.json | left: weighing before buying lets the purchase finish the weigh stage at the fruit row (mk_control_scales has no needs_item; it is the market's scales for any purchase); harmless, the tell stage is separate |
| market_haggler | tools/city/content/x_p_market.json | fault fixed: the last step, in reach from the start, ended the quest before the step its ending tells of (no_skip on `win`) |
| home_bauer | tools/city/content/x_p_serpentine.json | ok (sp_b_dish needs the glass) |
| home_pemberton | tools/city/content/x_p_serpentine.json | fault fixed + ending improved: Bosun looked at first, then mealworms bought, finished the quest at the market (mealworms kept); buying is its own no_skip stage, Bosun's act has its own feeding line at the last stage; the jump to the buying stage lands at the market |
| home_cube_a | tools/city/content/x_p_t1h1.json | fault fixed: the last step, in reach from the start, ended the quest before the step its ending tells of (no_skip on `water`) |
| home_cube_c | tools/city/content/x_p_t1h1.json | fault fixed: the last step, in reach from the start, ended the quest before the step its ending tells of (no_skip on `tune`) |
| home_okafor_cq | tools/city/content/x_p_t1h4.json | fault fixed: the last step, in reach from the start, ended the quest before the step its ending tells of (no_skip on `key`) |
| home_okafor_dx | tools/city/content/x_p_t1h4.json | fault fixed + ending improved: desc/done spoke to the player ("you"), now first person; the kettle before the rotator ended it (no_skip on `beam`); the kettle's own line at the last stage; diary topic `ham` |
| home_cube_b | tools/city/content/x_p_t2h1.json | left: Mette's chest (daily) is last and in reach; the landmarks are a game of looking, the ending holds without them |
| home_brandt | tools/city/content/x_p_t3h2.json | fault fixed: the last step, in reach from the start, ended the quest before the step its ending tells of (no_skip on `beds`) (the jar is once a day: a jar taken early waits for tomorrow) |
| home_mansour | tools/city/content/x_p_t4h2.json | fault fixed: the last step, in reach from the start, ended the quest before the step its ending tells of (no_skip on `landings`) |
| capsule_cassette | tools/city/content/x_p_t5h1.json | fault fixed: the last step, in reach from the start, ended the quest before the step its ending tells of (no_skip on `cassette`) |
| home_tulegenova | tools/city/content/x_p_unite.json | ok (un_album needs the postcard) |
| alley_feeder | tools/city/content/x_place_quests.json | ending improved: Artūrs Ferrari's after-talk (asks after the blue tit) |
| mayak_sunset | tools/city/content/x_place_quests.json | ok |
| falling_stars | tools/city/content/x_sky_events.json | fault fixed + ending improved: the diary said "looked through a telescope" for naked-eye meteors and satellites; now its own topic `night_sky` |
| jupiter_moons | tools/city/content/x_telescope.json | ok (morning at the stall; clouds are no dead end) |
| home_tadesse_sun | tools/city/content/x_twin_cylinder.json | fault fixed: the last step, in reach from the start, ended the quest before the step its ending tells of (no_skip on `wardrobe`) |

Counts: 119 walked; 28 with a fault fixed (4 of them with the ending improved too), 13 more endings improved, 5 left with a
reason, 73 ok.

## Checks

interiors.py --check (rerun leaves the tree clean), quest_audit.py (0 errors, the 6 warnings of the base), questsim, check_event_wiring,
check_quest_talk (254, 0 problems), daylog run.sh and build --check, check_localization (0 problems), check_unused_lines
(0 errors), citysim (925 passed), check_data, and agent L's check_quest_walk.py run against this tree (flat: 3, all p..z; the
allow-list's eight a..o lines stale, see above).

## Must be seen in the engine

- **home_pemberton** (Serpentine house, flat 1-19, Dev teleport `city.pt.sp_pem`): E on Bosun before buying mealworms: his
  everyday line, the quest stays on "buy". Buy mealworms in the market's bird row (the jump to that stage lands at the market):
  the quest moves to "show Bosun", no ending. E on Bosun: the feeding line (whiskers, Dariush's knee), then the done toast,
  postcard and 30 roubles.
- **home_okafor_dx** (capsule house on the slope, Gunnar's den): pour tea before the rotator: tea, no quest move. After the
  rotator and the note, E on the kettle: the "into Gunnar's log in ink" line and the ending in the first person. That evening
  (from 18:00) the diary has a radio-amateur line, not "the radio played old songs".
- **capsule_qsl** (capsule tower, Ilmar's transceiver): look at the QSL wall first: no ending. Tune, open the log, then the wall:
  the pinning line, then the toast.
- **Owner's done talks**: finish birds, maru_walk or lab_games, talk to the owner in his booth: one line each, once; not voiced
  (text only) until gen_voice runs for owner.birds_after.1, owner.maru_after.1, owner.night_watch_after.1. owner_supper's stages
  come first if it is still on.
- **Remarks on done** (quest_scenes.json): after awakening, walk past Nao at the club exit (10-21); after Perseids past Tyoma at
  the Sega; Sun Day past Vera; Town Day past Nao; sail opening past Stas; sail closing past Timur; mineral water past the owner's
  booth (4 m). Each says its line once (text, not voiced) and the journal gets its "heard" entry.
- **Residents**: after alley_feeder, talk to Artūrs Ferrari (pensioner, Wave house 13-03, likes benches and sunrise); after
  grandpa_portrait, to Klaus Liepa (bench by the sea at sunrise): their after-talk is said once before the greeting.
- **no_skip** (any of the 26 in the table): E on the last thing first (e.g. Nora's chart, the newspaper kiosk's stamp, the
  lost-and-found box): the act's own line, no ending, the quest stays; done in order, it ends as before.
- **Diary**: on a night with falling stars (`observe meteor` x10 for falling_stars), the evening's entry has a night-sky line
  (lying on my back, a satellite like a torch), not the telescope's; a day with the pump room has the mineral water line.

## Doubts

- The owner's and the remark lines are unvoiced: they show as text where the rest of the owner's lines speak.
- home_okafor_dx's rotator counts by day too (any_hour; its day lines say "DX at night!"); the ending's "a new line in the log"
  then tells of a contact the day lines did not give. Left: closing the act by day would lose the hint.
- A no_skip step done early must be done again; for an act that is once a day (home_brandt's seed jar) a
  last act tried early waits until tomorrow.
