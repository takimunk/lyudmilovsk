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

## Barks the hero meets in a week (mean over 20 runs)

| who / moment | lines heard | distinct | first repeat after (meetings) | (game hours) | generic share |
| --- | ---: | ---: | ---: | ---: | ---: |
| bakery (baker): hello | 7.0 | 5.3 | 2.3 (4/20 runs none) | 56 | 14% |
| bakery (baker): give | 7.0 | 4.6 | 2.5 | 59 | 64% |
| kiosk (seller): hello | 7.0 | 4.7 | 2.0 (1/20 runs none) | 48 | 21% |
| kiosk (seller): give | 7.0 | 3.3 | 2.5 | 61 | 100% |
| fish shop (fishmonger): hello | 4.0 | 2.9 | 1.8 (3/20 runs none) | 88 | 24% |
| fish shop (fishmonger): give | 4.0 | 2.8 | 2.1 (3/20 runs none) | 99 | 100% |
| neighbour, adult man: greeting | 7.0 | 5.5 | 3.2 (3/20 runs none) | 76 | 0% |
| neighbour, adult woman: greeting | 7.0 | 5.8 | 3.3 (3/20 runs none) | 79 | 0% |
| neighbour, granny: greeting | 7.0 | 6.0 | 2.6 (5/20 runs none) | 62 | 0% |
| neighbour, grandad: greeting | 7.0 | 5.8 | 2.4 (4/20 runs none) | 57 | 0% |
| neighbour, kid: greeting | 7.0 | 5.1 | 3.6 (1/20 runs none) | 87 | 0% |
| neighbour, teen: greeting | 7.0 | 4.8 | 3.5 | 85 | 0% |
| friend, pensioner (bench): wave | 7.0 | 3.5 | 2.3 | 55 | 0% |
| friend, pensioner (bench): greeting | 7.0 | 6.5 | 4.0 (12/20 runs none) | 96 | 0% |
| friend, pensioner (bench): bench talk | 12.0 | 9.6 | 5.5 | 77 | 0% |
| friend, fisherman (bench): wave | 7.0 | 3.7 | 2.2 | 53 | 0% |
| friend, fisherman (bench): greeting | 7.0 | 6.1 | 4.5 (7/20 runs none) | 107 | 0% |
| cafe (barista): hello | 3.0 | 2.5 | 1.5 (9/20 runs none) | 74 | 23% |
| cafe (barista): give | 3.0 | 2.4 | 1.7 (7/20 runs none) | 81 | 100% |
| friend, fisherman (bench): bench talk | 9.0 | 7.3 | 5.7 (2/20 runs none) | 77 | 0% |

All barks: first repeat after 3.0 meetings on average; 17% of what is heard comes from generic sets.

### Sets and lines by moment, bond levels and conditions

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

## Named residents' plain talk (npc_dialogue.txt, quests left out; 20 runs)

| resident | again | sun states | talks in the week | distinct | first repeat (talk no.) | (game hours) |
| --- | ---: | --- | ---: | ---: | ---: | ---: |
| Owner | 7 | cloudy,day,low,night | 9.6 | 8.6 | 7.3 | 110 |
| Clerk | 7 | cloudy,day,low,night | 9.3 | 8.4 | 7.5 | 112 |
| Streamer | 7 | cloudy,day,low,night | 9.4 | 8.5 | 6.9 | 114 |
| Kid_boy | 7 | cloudy,day,low,night | 10.0 | 8.8 | 7.0 | 109 |
| Kid_girl | 7 | cloudy,day,low,night | 9.4 | 8.4 | 6.7 | 104 |
| Guy_a | 7 | cloudy,day,low,night | 9.7 | 8.7 | 6.0 | 101 |
| Guy_b | 7 | cloudy,day,low,night | 9.6 | 8.7 | 6.9 | 109 |
| Girl_a | 7 | cloudy,day,low,night | 10.1 | 8.9 | 7.4 | 106 |
| Girl_b | 7 | cloudy,day,low,night | 9.7 | 8.7 | 7.3 | 107 |
| Nao | 7 | cloudy,day,low,night | 9.4 | 8.2 | 6.1 | 96 |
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
| Ranger | 15 | cloudy,day,low,night | 9.5 | 8.8 | 7.0 | 105 |
| Melnikova_anya | 2 | - | 9.6 | 2.0 | 2.0 | 31 |
| Ito_ren | 2 | - | 9.3 | 2.0 | 2.0 | 32 |
| Savin_gleb | 2 | - | 9.3 | 2.0 | 2.0 | 30 |
| Okada_kiyo | 2 | - | 9.6 | 2.0 | 2.0 | 32 |
| Vetrov_gordey | 11 | cloudy,day,low,night | 9.9 | 9.2 | 6.7 | 103 |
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

Named residents: first repeat at talk 4.8 on average; 13 of 56 have all four sun states.

## Staff talk at the city's counters (talk.json)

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

## Tea at the hosts' (friends/content.py)

10 hosts, 5 lines each (welcome, three answers, goodbye): the same every tea, one a week, no variant by the moment (the tea page reads fixed keys: LyudFriends.cpp `friends.tea.<host>.welcome|a1..a3|bye`).
