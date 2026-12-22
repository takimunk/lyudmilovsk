# What the residents say to the hero: repeats, people, counters (2026-12-22)

Branch `res-talk-b-1222` (on `quests-polish-1222`). A text pass on the people's own words to the hero: bench talk and the
friends' lines, greetings, the counters and their staff, the named residents' plain talk (`npc_dialogue.txt`, not the
quest lines), the city interiors' staff topics. Town small talk over the heads (townchat, towndays, street, rumours) is the
sister pass `res-talk-a-1222`. Text only: no behaviour, no voiced line touched (new lines are text-only: the dialogue page
and the bubbles show a line without a voice as its subtitle, `ANpcTalkDirector::ShowLine` plays a voice only when one is found).

Measured with `tools/talk_repeat_people.py` (committed): a simulated week at the end of October under the selection rules
of `LyudBarks::FBook::PickLine` (weighted sets, the last 64 lines, greetings and events repeat rather than stay silent),
`UNpcDialogueSubsystem::StartTalk` (first, again in turn, a sun line every third later talk) and the staff talk's
`TopicsNow`. The script's docstring lists the week's assumptions (the sky per day, the counters, the neighbours, the
friends, the bonds rising).

## Before

### Barks the hero meets in a week (mean over 20 runs)

| who / moment | lines heard | distinct | repeated | first repeat at meeting (none = heard + 1) | (game hours) | generic share |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| bakery (baker): hello | 7.0 | 5.3 | 24% | 3.5 | 56 | 14% |
| bakery (baker): give | 7.0 | 4.6 | 34% | 2.5 | 59 | 64% |
| kiosk (seller): hello | 7.0 | 4.7 | 33% | 2.3 | 48 | 21% |
| kiosk (seller): give | 7.0 | 3.3 | 53% | 2.5 | 61 | 100% |
| fish shop (fishmonger): hello | 4.0 | 2.9 | 28% | 2.3 | 88 | 24% |
| fish shop (fishmonger): give | 4.0 | 2.8 | 30% | 2.5 | 99 | 100% |
| neighbour, adult man: greeting | 7.0 | 5.4 | 23% | 3.9 | 76 | 0% |
| neighbour, adult woman: greeting | 7.0 | 5.8 | 18% | 4.0 | 79 | 0% |
| neighbour, granny: greeting | 7.0 | 6.0 | 14% | 4.0 | 66 | 0% |
| neighbour, grandad: greeting | 7.0 | 5.9 | 16% | 3.5 | 57 | 0% |
| neighbour, kid: greeting | 7.0 | 5.0 | 28% | 3.8 | 90 | 0% |
| neighbour, teen: greeting | 7.0 | 4.7 | 33% | 3.5 | 85 | 0% |
| friend, pensioner (bench): wave | 7.0 | 3.5 | 51% | 2.3 | 55 | 0% |
| friend, pensioner (bench): greeting | 7.0 | 6.5 | 7% | 6.4 | 96 | 0% |
| friend, pensioner (bench): bench talk | 12.0 | 9.6 | 20% | 5.5 | 77 | 0% |
| friend, fisherman (bench): wave | 7.0 | 3.8 | 46% | 2.2 | 53 | 0% |
| friend, fisherman (bench): greeting | 7.0 | 6.1 | 13% | 5.7 | 107 | 0% |
| cafe (barista): hello | 3.0 | 2.5 | 18% | 2.6 | 74 | 23% |
| cafe (barista): give | 3.0 | 2.4 | 22% | 2.5 | 81 | 100% |
| friend, fisherman (bench): bench talk | 9.0 | 7.3 | 18% | 6.1 | 77 | 0% |

All barks: 26% of the lines heard in the week are repeats; the first repeat comes at meeting 3.6 on average; 17% of what is heard comes from generic sets.

#### Sets and lines by moment, bond levels and conditions

| moment | sets | lines | generic lines | bond levels with no set of their own | conditions used |
| --- | ---: | ---: | ---: | --- | --- |
| greetings (to = hero) | 100 | 226 | 0 | - | age, at, bond, doing, festival, hours, job, met, months, sex, temper, weather, weekday |
| counter_hello | 8 | 19 | 4 | - | bond, festival, hours, met |
| counter_give | 2 | 6 | 4 | friendly | bond |
| queue_next / queue_join | 2 | 8 | 8 | friendly, friend, close |  |
| friend_wave | 3 | 8 | 0 | friendly | age, bond, hours |
| friend_bench | 31 | 72 | 0 | friendly | age, bond, festival, hours, job, weather, weekday |
| friend_card / friend_gift / friend_outing | 8 | 18 | 0 | - | age, bond |

Conditions the formats support that none of these moments uses: has, manner, need, sun, today.

### Named residents' plain talk (npc_dialogue.txt, quests left out; 20 runs)

| resident | again | sun states | talks in the week | distinct | first repeat at later talk (none = talks + 1) | (game hours) |
| --- | ---: | --- | ---: | ---: | ---: | ---: |
| Owner | 7 | cloudy,day,low,night | 9.6 | 8.6 | 7.8 | 110 |
| Clerk | 7 | cloudy,day,low,night | 9.3 | 8.4 | 8.4 | 112 |
| Streamer | 7 | cloudy,day,low,night | 9.4 | 8.5 | 7.6 | 114 |
| Kid_boy | 7 | cloudy,day,low,night | 10.0 | 8.8 | 7.2 | 109 |
| Kid_girl | 7 | cloudy,day,low,night | 9.4 | 8.4 | 7.5 | 104 |
| Guy_a | 7 | cloudy,day,low,night | 9.7 | 8.7 | 7.7 | 101 |
| Guy_b | 7 | cloudy,day,low,night | 9.6 | 8.7 | 7.8 | 109 |
| Girl_a | 7 | cloudy,day,low,night | 10.1 | 8.9 | 8.2 | 106 |
| Girl_b | 7 | cloudy,day,low,night | 9.7 | 8.7 | 8.2 | 107 |
| Nao | 7 | cloudy,day,low,night | 9.4 | 8.2 | 6.7 | 96 |
| Zotov_lev | 4 | low,night | 9.8 | 5.0 | 4.5 | 71 |
| Zotova_galina | 4 | low,night | 9.6 | 4.8 | 4.4 | 71 |
| Sato_kei | 4 | low,night | 9.3 | 5.0 | 4.6 | 80 |
| Sato_mila | 4 | day,low | 9.6 | 4.8 | 4.2 | 68 |
| Sato_yuki | 4 | day,low | 9.9 | 4.6 | 4.0 | 60 |
| Korneev_ivan | 5 | day,low | 9.6 | 5.8 | 5.3 | 89 |
| Korneeva_nina | 4 | day,low | 9.8 | 4.8 | 4.2 | 73 |
| Belov_misha | 4 | low,night | 9.3 | 5.0 | 4.6 | 76 |
| Orlova_tanya | 4 | cloudy,day | 9.6 | 5.2 | 4.7 | 77 |
| Lange_pyotr | 4 | day,low | 9.7 | 4.7 | 4.1 | 60 |
| Kimura_dasha | 4 | low,night | 9.5 | 4.9 | 4.3 | 69 |
| Li_vika | 4 | cloudy,night | 9.3 | 5.2 | 5.0 | 84 |
| Valiev_rustam | 4 | low,night | 9.2 | 4.8 | 4.3 | 71 |
| Nishimura_aya | 4 | day,low | 9.6 | 4.7 | 4.2 | 68 |
| Sorokin_oleg | 4 | cloudy,day | 9.8 | 5.2 | 4.7 | 74 |
| Khuazhev_aslan | 4 | day,night | 9.5 | 5.0 | 4.4 | 71 |
| Guseva_valentina | 4 | cloudy,day | 9.3 | 5.0 | 4.5 | 72 |
| Ranger | 15 | cloudy,day,low,night | 9.5 | 8.8 | 8.0 | 105 |
| Melnikova_anya | 2 | - | 9.6 | 2.0 | 2.0 | 31 |
| Ito_ren | 2 | - | 9.3 | 2.0 | 2.0 | 32 |
| Savin_gleb | 2 | - | 9.3 | 2.0 | 2.0 | 30 |
| Okada_kiyo | 2 | - | 9.6 | 2.0 | 2.0 | 32 |
| Vetrov_gordey | 11 | cloudy,day,low,night | 9.9 | 9.2 | 8.0 | 103 |
| Ship_gromov | 4 | cloudy,day,low,night | 9.8 | 6.2 | 5.8 | 91 |
| Ship_vais | 4 | cloudy,day,night | 9.3 | 5.7 | 5.3 | 87 |
| Ship_taras | 4 | cloudy,day,low | 8.8 | 5.7 | 5.3 | 92 |
| Ship_nonna | 4 | cloudy,low,night | 9.4 | 5.5 | 5.2 | 86 |
| Ship_givi | 4 | cloudy,low,night | 9.3 | 5.5 | 5.1 | 84 |
| Ship_zoya | 4 | day,night | 9.5 | 5.0 | 4.3 | 74 |
| Ship_pasha | 4 | day,low | 9.0 | 4.8 | 4.2 | 71 |
| Ship_lev | 4 | day,night | 9.4 | 4.8 | 4.3 | 69 |
| Ship_einar | 4 | day,night | 9.7 | 4.7 | 4.3 | 68 |
| Ship_vitya | 4 | low,night | 9.2 | 4.8 | 4.5 | 67 |
| Ship_rimma | 4 | cloudy,day,night | 9.7 | 5.8 | 5.5 | 88 |
| Ship_blum | 4 | low,night | 9.6 | 4.7 | 4.2 | 69 |
| Ship_otar | 4 | low,night | 9.4 | 4.8 | 4.3 | 74 |
| Ship_kostya | 4 | day,night | 9.7 | 5.1 | 4.5 | 73 |
| Ship_asta | 4 | cloudy,low,night | 9.2 | 5.4 | 5.1 | 85 |
| Ship_vera | 4 | cloudy,day,low | 9.9 | 5.7 | 5.2 | 82 |
| Ship_misha | 4 | low,night | 9.8 | 5.0 | 4.6 | 71 |
| Ship_olya | 4 | day,low | 9.6 | 4.7 | 4.2 | 75 |
| Ship_albert | 4 | cloudy,low,night | 9.5 | 5.6 | 5.3 | 93 |
| Ship_haruto | 4 | cloudy,day,low | 9.2 | 5.5 | 5.0 | 82 |
| Ship_senya | 4 | day,low,night | 9.4 | 5.5 | 4.7 | 73 |
| Ship_faina | 4 | cloudy,day,low | 9.1 | 5.5 | 5.2 | 90 |
| Ship_inga | 4 | cloudy,day,low | 9.2 | 5.3 | 4.8 | 79 |

Named residents: first repeat at talk 5.1 on average; 13 of 56 have all four sun states.

### Staff talk at the city's counters (talk.json)

| trade | topics | answer lines | lines with a condition | conditions |
| --- | ---: | ---: | ---: | --- |
| alley | 2 | 5 | 0 | - |
| bakery | 3 | 6 | 2 | festival, h |
| beer | 3 | 5 | 2 | did, festival |
| bh | 6 | 18 | 8 | after, date, h, have |
| books | 3 | 5 | 1 | weather |
| buffet | 2 | 6 | 3 | d, festival, h |
| cable | 5 | 13 | 2 | h, weather |
| cafe | 5 | 10 | 4 | d, did, h |
| canteen | 4 | 8 | 0 | - |
| clinic | 3 | 7 | 3 | did, h, weather |
| cloak | 3 | 7 | 2 | weather |
| cog | 7 | 16 | 8 | count, d, did, read |
| dairy | 1 | 2 | 0 | - |
| dumplings | 3 | 6 | 2 | read, weather |
| fair | 3 | 6 | 3 | did, festival |
| fairx | 15 | 30 | 4 | after, did |
| farlight | 10 | 19 | 0 | - |
| fish | 4 | 9 | 2 | h, weather |
| flowers | 3 | 8 | 4 | d, h |
| hall | 15 | 31 | 5 | d, h, have |
| icecream | 3 | 9 | 5 | h, weather |
| job | 1 | 2 | 1 | have |
| keeper | 8 | 24 | 16 | after, did, every, h, read, weather |
| lib | 7 | 21 | 13 | count, d, did, h, read, weather |
| library | 5 | 14 | 4 | count, d, read |
| lifeguard | 5 | 10 | 2 | weather |
| market | 6 | 16 | 5 | count, festival, h, have |
| news | 5 | 15 | 7 | count, d, read, weather |
| pasty | 3 | 5 | 2 | h, weather |
| photo | 5 | 9 | 2 | d, did |
| ps | 7 | 18 | 9 | after, did, festival, heard, weather |
| pu_barber | 3 | 6 | 3 | festival, h, weather |
| rassvet | 6 | 22 | 16 | d, did |
| rental | 3 | 5 | 1 | weather |
| repair | 3 | 8 | 3 | d, did, h |
| sail | 12 | 29 | 4 | have, weather |
| sana | 3 | 6 | 3 | h, weather |
| sanatorium | 1 | 2 | 0 | - |
| sand | 10 | 23 | 13 | count, d, did, h, read, stay |
| school | 1 | 2 | 0 | - |
| seagull | 3 | 6 | 3 | festival, h, weather |
| ship | 24 | 58 | 18 | count, d, flag |
| souvenir | 6 | 12 | 2 | count, weather |
| sport | 3 | 7 | 4 | d, did |
| stall | 3 | 7 | 3 | festival, weather |
| store | 3 | 7 | 3 | festival, h, weather |
| street_icecream | 2 | 59 | 0 | - |
| street_kvass | 5 | 82 | 0 | - |
| t3 | 9 | 22 | 13 | count, d, did, h, weather |
| tarelka | 3 | 8 | 4 | count, did, h, weather |
| tobacco | 3 | 8 | 3 | count, heard, weather |
| wfair | 7 | 129 | 0 | - |

Staff talk: 52 trades, 868 answer lines, 25% of them depend on the moment (hour, day, weather, festival, what he did).

### Tea at the hosts' (friends/content.py)

10 hosts, 5 lines each (welcome, three answers, goodbye): the same every tea, one a week, no variant by the moment (the tea page reads fixed keys: LyudFriends.cpp `friends.tea.<host>.welcome|a1..a3|bye`).

## What was done (worst first)

1. **Counters** (`tools/barks/lines/09_counters.txt`): the hello and the handover were the thinnest (19 and 6 lines, the
   kiosk's handover 100% generic, a repeat by the second or third visit). Now 71 hello lines and 31 handover lines in
   layers the format already had: the server's trade in its own words (the baker's rye and crust, the fishmonger's ice
   and newspaper, the barista's pot and foam, the cashier's till, the cook's dumplings, the bookseller, the vendor), the
   sky (rain, cold, fog, wind, the fishmonger when the boats stay in), the hour (dawn, the low sun, late), Monday and the
   weekend, `met = seen`, `bond = friendly | close`, and the server's own day (`today`: birthday, payday, a cold, a short
   night; `need = tired`). The line's calls have trades, the evening, elders, children, the rain.
2. **Named residents' plain talk** (`npc_dialogue.txt`, words in `Localization/quests` and the main tables): the
   Academgorodok's seventeen had four later talks and two sun states, the North's four campers two and none. Each now has
   seven (the campers five) and all four sun states: 134 new lines, text only, every one in the speaker's own way and
   naming the people around them (Korneev's "Хороший улов", Nina's "Мужчины." and "милок", Mila's "это я как врач
   говорю", Sorokin's "фамилия обязывает", Rustam's "сначала скажу «нет»", Valentina's "сразу говорю", Aslan's "дорогой",
   Lange's three-word sentences; ja keeps each one's pronoun: Korneev わし, Lange 俺, Kei 僕, Valentina あたし, Sorokin and
   Rustam 私; the hero asks politely and says 僕 where he must).
3. **Friends** (`13_friends.txt`): waves went from 8 lines to 27 (elders, the afternoon, the evening, rain, wind, cold,
   the low sun, a fisherman, after school, the weekend, a close friend); bench talk from 72 to 111: the trades nobody had
   (65 researchers, homemakers, clerks, baristas and station staff, cleaners), fog, wind, damp, the sunset and the sunrise,
   night, autumn, the weekend, Monday, a close friend's confidences, the friend's own day (birthday, payday, pension, a
   cold, tired).
4. **Greetings** (`01_greetings.txt`): rain, fog, cold, wind, a clear morning, the sunset and sunrise, Monday and Sunday,
   `met = seen | known`, the young by school hours, the afternoon, the weekend, rain and knowing him; what today is for the
   speaker and what they carry (flowers, bread, a catch).
5. **The city's staff talk** (`tools/city/content/talk.json`, `x_farlight.json`, words in `strings/`): 33 answers on 31
   topics that had nothing for the moment now notice the weather, the hour, the day and the holiday (the rare books in the
   damp, the bikes on a clear day, the red flag in fog, the dumplings in the cold, kvass after dark, the bakery cat on the
   warm loaves, the store's Monday stocktaking, Tamm the keeper at night and in the wind).

Generators rerun: `tools/barks/build_barks.py` (reproduced the committed tables before the change), `tools/city/interiors.py`
(the same: only the new lines in its outputs). Not touched: the ship's people (`tools/ship/cruise_talk.py` does not
reproduce the committed `Content/UI/quests.json`: it moves `yellow_arrow`), the tea at the hosts', the gift thanks and the
circles' meeting lines (their keys and counts are fixed in C++: `LyudFriends.cpp` `friends.tea.<host>.*`, `line.friends.gift.<word>.1..5|4|3`,
`LyudCircles.cpp` `first|missed|again|thanks|r1..r6|bye`), the canteen's two topics (`x_kitchen.json` is not in the
json dump's format, a rewrite would touch every line), the voiced lines and `localization/voice.json`.

## After

### Barks the hero meets in a week (mean over 20 runs)

| who / moment | lines heard | distinct | repeated | first repeat at meeting (none = heard + 1) | (game hours) | generic share |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| bakery (baker): hello | 7.0 | 6.3 | 9% | 6.3 | 110 | 2% |
| bakery (baker): give | 7.0 | 6.0 | 14% | 4.9 | 93 | 9% |
| kiosk (seller): hello | 7.0 | 6.0 | 15% | 4.2 | 80 | 6% |
| kiosk (seller): give | 7.0 | 5.6 | 20% | 4.3 | 81 | 13% |
| fish shop (fishmonger): hello | 4.0 | 3.8 | 6% | 4.4 | 96 | 8% |
| fish shop (fishmonger): give | 4.0 | 3.4 | 15% | 3.5 | 96 | 5% |
| neighbour, adult man: greeting | 7.0 | 6.3 | 10% | 5.9 | 91 | 0% |
| neighbour, adult woman: greeting | 7.0 | 6.2 | 12% | 5.2 | 78 | 0% |
| neighbour, granny: greeting | 7.0 | 6.3 | 10% | 5.8 | 104 | 0% |
| neighbour, grandad: greeting | 7.0 | 6.2 | 11% | 5.0 | 72 | 0% |
| neighbour, kid: greeting | 7.0 | 5.7 | 19% | 4.9 | 99 | 0% |
| neighbour, teen: greeting | 7.0 | 5.9 | 16% | 4.8 | 76 | 0% |
| friend, pensioner (bench): wave | 7.0 | 5.7 | 19% | 3.9 | 83 | 0% |
| friend, pensioner (bench): greeting | 7.0 | 6.3 | 9% | 5.5 | 92 | 0% |
| friend, pensioner (bench): bench talk | 12.0 | 10.2 | 15% | 6.5 | 80 | 0% |
| friend, fisherman (bench): wave | 7.0 | 5.4 | 23% | 4.3 | 95 | 0% |
| friend, fisherman (bench): greeting | 7.0 | 6.2 | 11% | 5.6 | 96 | 0% |
| cafe (barista): hello | 3.0 | 2.9 | 5% | 3.6 | 80 | 8% |
| cafe (barista): give | 3.0 | 2.7 | 10% | 3.2 | 64 | 5% |
| friend, fisherman (bench): bench talk | 9.0 | 8.0 | 11% | 7.0 | 66 | 0% |

All barks: 13% of the lines heard in the week are repeats; the first repeat comes at meeting 4.9 on average; 2% of what is heard comes from generic sets.

#### Sets and lines by moment, bond levels and conditions

| moment | sets | lines | generic lines | bond levels with no set of their own | conditions used |
| --- | ---: | ---: | ---: | --- | --- |
| greetings (to = hero) | 136 | 282 | 0 | - | age, at, bond, doing, festival, has, hours, job, met, months, need, sex, sun, temper, today, weather, weekday |
| counter_hello | 35 | 71 | 4 | - | bond, festival, hours, job, met, need, sun, today, weather, weekday |
| counter_give | 16 | 31 | 4 | - | bond, hours, job, met, weather, weekday |
| queue_next / queue_join | 8 | 16 | 11 | friendly, friend, close | age, hours, job, weather |
| friend_wave | 14 | 27 | 0 | friendly | age, bond, hours, job, sun, weather, weekday |
| friend_bench | 53 | 111 | 0 | friendly | age, bond, festival, hours, job, months, need, sun, today, weather, weekday |
| friend_card / friend_gift / friend_outing | 8 | 18 | 0 | - | age, bond |

Conditions the formats support that none of these moments uses: manner.

### Named residents' plain talk (npc_dialogue.txt, quests left out; 20 runs)

| resident | again | sun states | talks in the week | distinct | first repeat at later talk (none = talks + 1) | (game hours) |
| --- | ---: | --- | ---: | ---: | ---: | ---: |
| Owner | 7 | cloudy,day,low,night | 9.6 | 8.6 | 7.8 | 110 |
| Clerk | 7 | cloudy,day,low,night | 9.3 | 8.4 | 8.4 | 112 |
| Streamer | 7 | cloudy,day,low,night | 9.4 | 8.5 | 7.6 | 114 |
| Kid_boy | 7 | cloudy,day,low,night | 10.0 | 8.8 | 7.2 | 109 |
| Kid_girl | 7 | cloudy,day,low,night | 9.4 | 8.4 | 7.5 | 104 |
| Guy_a | 7 | cloudy,day,low,night | 9.7 | 8.7 | 7.7 | 101 |
| Guy_b | 7 | cloudy,day,low,night | 9.6 | 8.7 | 7.8 | 109 |
| Girl_a | 7 | cloudy,day,low,night | 10.1 | 8.9 | 8.2 | 106 |
| Girl_b | 7 | cloudy,day,low,night | 9.7 | 8.7 | 8.2 | 107 |
| Nao | 7 | cloudy,day,low,night | 9.4 | 8.2 | 6.7 | 96 |
| Zotov_lev | 7 | cloudy,day,low,night | 9.8 | 8.8 | 7.9 | 99 |
| Zotova_galina | 7 | cloudy,day,low,night | 9.6 | 8.6 | 7.5 | 113 |
| Sato_kei | 7 | cloudy,day,low,night | 9.3 | 8.6 | 7.5 | 98 |
| Sato_mila | 7 | cloudy,day,low,night | 9.6 | 8.7 | 7.3 | 101 |
| Sato_yuki | 7 | cloudy,day,low,night | 9.9 | 8.8 | 7.8 | 108 |
| Korneev_ivan | 8 | cloudy,day,low,night | 9.6 | 8.8 | 7.9 | 102 |
| Korneeva_nina | 7 | cloudy,day,low,night | 9.8 | 8.9 | 8.7 | 114 |
| Belov_misha | 7 | cloudy,day,low,night | 9.3 | 8.6 | 8.1 | 117 |
| Orlova_tanya | 7 | cloudy,day,low,night | 9.6 | 8.4 | 7.0 | 105 |
| Lange_pyotr | 7 | cloudy,day,low,night | 9.7 | 8.6 | 7.2 | 98 |
| Kimura_dasha | 7 | cloudy,day,low,night | 9.5 | 8.4 | 7.1 | 102 |
| Li_vika | 7 | cloudy,day,low,night | 9.3 | 8.4 | 7.2 | 104 |
| Valiev_rustam | 7 | cloudy,day,low,night | 9.2 | 8.4 | 8.3 | 112 |
| Nishimura_aya | 7 | cloudy,day,low,night | 9.6 | 8.4 | 7.3 | 105 |
| Sorokin_oleg | 7 | cloudy,day,low,night | 9.8 | 8.9 | 8.3 | 109 |
| Khuazhev_aslan | 7 | cloudy,day,low,night | 9.5 | 8.6 | 7.8 | 103 |
| Guseva_valentina | 7 | cloudy,day,low,night | 9.3 | 8.7 | 7.8 | 106 |
| Ranger | 15 | cloudy,day,low,night | 9.5 | 8.8 | 8.0 | 105 |
| Melnikova_anya | 5 | cloudy,day,low,night | 9.6 | 7.2 | 6.3 | 98 |
| Ito_ren | 5 | cloudy,day,low,night | 9.3 | 6.7 | 6.0 | 97 |
| Savin_gleb | 5 | cloudy,day,low,night | 9.3 | 6.8 | 5.9 | 92 |
| Okada_kiyo | 5 | cloudy,day,low,night | 9.6 | 7.0 | 6.6 | 103 |
| Vetrov_gordey | 11 | cloudy,day,low,night | 9.9 | 9.2 | 8.0 | 103 |
| Ship_gromov | 4 | cloudy,day,low,night | 9.8 | 6.2 | 5.8 | 91 |
| Ship_vais | 4 | cloudy,day,night | 9.3 | 5.7 | 5.3 | 87 |
| Ship_taras | 4 | cloudy,day,low | 8.8 | 5.7 | 5.3 | 92 |
| Ship_nonna | 4 | cloudy,low,night | 9.4 | 5.5 | 5.2 | 86 |
| Ship_givi | 4 | cloudy,low,night | 9.3 | 5.5 | 5.1 | 84 |
| Ship_zoya | 4 | day,night | 9.5 | 5.0 | 4.3 | 74 |
| Ship_pasha | 4 | day,low | 9.0 | 4.8 | 4.2 | 71 |
| Ship_lev | 4 | day,night | 9.4 | 4.8 | 4.3 | 69 |
| Ship_einar | 4 | day,night | 9.7 | 4.7 | 4.3 | 68 |
| Ship_vitya | 4 | low,night | 9.2 | 4.8 | 4.5 | 67 |
| Ship_rimma | 4 | cloudy,day,night | 9.7 | 5.8 | 5.5 | 88 |
| Ship_blum | 4 | low,night | 9.6 | 4.7 | 4.2 | 69 |
| Ship_otar | 4 | low,night | 9.4 | 4.8 | 4.3 | 74 |
| Ship_kostya | 4 | day,night | 9.7 | 5.1 | 4.5 | 73 |
| Ship_asta | 4 | cloudy,low,night | 9.2 | 5.4 | 5.1 | 85 |
| Ship_vera | 4 | cloudy,day,low | 9.9 | 5.7 | 5.2 | 82 |
| Ship_misha | 4 | low,night | 9.8 | 5.0 | 4.6 | 71 |
| Ship_olya | 4 | day,low | 9.6 | 4.7 | 4.2 | 75 |
| Ship_albert | 4 | cloudy,low,night | 9.5 | 5.6 | 5.3 | 93 |
| Ship_haruto | 4 | cloudy,day,low | 9.2 | 5.5 | 5.0 | 82 |
| Ship_senya | 4 | day,low,night | 9.4 | 5.5 | 4.7 | 73 |
| Ship_faina | 4 | cloudy,day,low | 9.1 | 5.5 | 5.2 | 90 |
| Ship_inga | 4 | cloudy,day,low | 9.2 | 5.3 | 4.8 | 79 |

Named residents: first repeat at talk 6.4 on average; 34 of 56 have all four sun states.

### Staff talk at the city's counters (talk.json)

| trade | topics | answer lines | lines with a condition | conditions |
| --- | ---: | ---: | ---: | --- |
| alley | 2 | 5 | 0 | - |
| bakery | 3 | 8 | 4 | festival, h, weather |
| beer | 3 | 7 | 4 | did, festival, h, weather |
| bh | 6 | 18 | 8 | after, date, h, have |
| books | 3 | 8 | 4 | d, h, weather |
| buffet | 2 | 6 | 3 | d, festival, h |
| cable | 5 | 14 | 3 | h, weather |
| cafe | 5 | 10 | 4 | d, did, h |
| canteen | 4 | 8 | 0 | - |
| clinic | 3 | 8 | 4 | did, h, weather |
| cloak | 3 | 8 | 3 | festival, weather |
| cog | 7 | 17 | 9 | count, d, did, h, read |
| dairy | 1 | 2 | 0 | - |
| dumplings | 3 | 8 | 4 | h, read, weather |
| fair | 3 | 6 | 3 | did, festival |
| fairx | 15 | 30 | 4 | after, did |
| farlight | 10 | 22 | 3 | h, weather |
| fish | 4 | 11 | 4 | h, weather |
| flowers | 3 | 8 | 4 | d, h |
| hall | 15 | 31 | 5 | d, h, have |
| icecream | 3 | 9 | 5 | h, weather |
| job | 1 | 2 | 1 | have |
| keeper | 8 | 25 | 17 | after, did, every, h, read, weather |
| lib | 7 | 21 | 13 | count, d, did, h, read, weather |
| library | 5 | 14 | 4 | count, d, read |
| lifeguard | 5 | 12 | 4 | h, weather |
| market | 6 | 17 | 6 | count, festival, h, have |
| news | 5 | 15 | 7 | count, d, read, weather |
| pasty | 3 | 6 | 3 | festival, h, weather |
| photo | 5 | 10 | 3 | d, did, weather |
| ps | 7 | 18 | 9 | after, did, festival, heard, weather |
| pu_barber | 3 | 6 | 3 | festival, h, weather |
| rassvet | 6 | 22 | 16 | d, did |
| rental | 3 | 8 | 4 | weather |
| repair | 3 | 8 | 3 | d, did, h |
| sail | 12 | 29 | 4 | have, weather |
| sana | 3 | 6 | 3 | h, weather |
| sanatorium | 1 | 2 | 0 | - |
| sand | 10 | 23 | 13 | count, d, did, h, read, stay |
| school | 1 | 2 | 0 | - |
| seagull | 3 | 7 | 4 | festival, h, weather |
| ship | 24 | 58 | 18 | count, d, flag |
| souvenir | 6 | 13 | 3 | count, festival, weather |
| sport | 3 | 8 | 5 | d, did |
| stall | 3 | 8 | 4 | festival, weather |
| store | 3 | 9 | 5 | d, festival, h, weather |
| street_icecream | 2 | 59 | 0 | - |
| street_kvass | 5 | 82 | 0 | - |
| t3 | 9 | 22 | 13 | count, d, did, h, weather |
| tarelka | 3 | 8 | 4 | count, did, h, weather |
| tobacco | 3 | 8 | 3 | count, heard, weather |
| wfair | 7 | 129 | 0 | - |

Staff talk: 52 trades, 901 answer lines, 28% of them depend on the moment (hour, day, weather, festival, what he did).

### Tea at the hosts' (friends/content.py)

10 hosts, 5 lines each (welcome, three answers, goodbye): the same every tea, one a week, no variant by the moment (the tea page reads fixed keys: LyudFriends.cpp `friends.tea.<host>.welcome|a1..a3|bye`).

## In short

| measure | before | after |
| --- | ---: | ---: |
| barks heard in the week that are repeats (counters, greetings, waves, bench) | 26% | 13% |
| ... from generic sets (the same for anybody at any moment) | 17% | 2% |
| first repeat, at meeting | 3.6 | 4.9 |
| the 21 residents given new talk: distinct share of a week's talks | 46% | 87% |
| ... first repeat at later talk (game hours) | 4.0 (65 h) | 7.4 (104 h) |
| named residents with all four sun states | 13 of 56 | 34 of 56 |
| staff answers that depend on the moment | 25% of 868 | 28% of 901 |

Open: the friendly level has no wave or bench line because only friends wave and sit with him (`LyudFriends.cpp`); the
queue's calls have no bond lines (the server calls the line, not him); `manner` is the one condition no hero-facing
moment uses; the cruise's 22 people still have four later talks each; the tea, the gift thanks and the circles' weekly
lines are fixed in count by the C++. The new named-resident lines have no voice: on a voiced person the page shows them
as a subtitle with no lips moving, the next E turns them (`ANpcTalkDirector::ShowLine`). `tools/gen_voice.py` lists them
as missing; voicing them is paid generation (ask Dima).
