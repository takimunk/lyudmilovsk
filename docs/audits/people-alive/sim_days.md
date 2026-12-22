# Ten residents, a Wednesday and a Saturday (sim side), 2026-12-22

I followed ten residents through the sim (`tools/peoplesim`, Doing starts per person) on Wednesday and Saturday of the
first week. I compared the base, origin/people-spacing2, with branch people-alive. The question was what looks
mechanical to somebody who stops and watches. The scope is the sim: choices, timing, repeats, reactions. Gestures and
idles belong to the manners layer (PeopleManners, another agent) and are only noted here.

## The ten

| who | what | base: what looked mechanical | now |
|---|---|---|---|
| t_kowalski_karim | 85, pensioner | Wed: shop_town at W1-U18, then chat, then shop_town again, ~20 times (10:24, 10:32, …) | fish, stroll, sunrise, coffee, a bench, seeds and pigeons, a chat, the diner, a culture evening. Shop 4-5 times (likes shop 0.62) |
| t_dubois_sachiko | 7, pupil | Out of school on the same minute as the whole class; then kite, kite, stroll, stroll | school lets out over a few minutes; kite, playground, park, swans, homework, cascade |
| t_beridze_alejandro | 44, clerk | Office ends with everybody's at 18:00 sharp; Sat: kite, eat_out, kite, eat_out | leaves a few minutes late by key; Sat: fishing, birdwatching on the island, market, kite. eat_out is still 3-4 times |
| t_bergstrom_hanna | 46, station barista, owl | Sat: eat_out 7 times (W1-U07 twice and a coffee there in under two hours) | Sat: swim, club, a bench, a nap, sunset, culture evening. eat_out twice |
| t_lee_brandon | 19, student with a cold | Sat: sea_air at S-PROMENADE-TOWN 8 times | Sat: market, diner, painting on the island, club, sea air 3-4 times. Wed with the cold is home churn (eat/rest), which can't be seen |
| t_papadopoulos_marketa | 69, pensioner | Wed: sit_bench at P-T5H1-BENCHES 14 times running; coffee twice at one café | fishing, café, a long stroll, the pension office, benches at different terraces, cascade |
| t_beketov_yuri | 66, sanatorium guest | Wed: shop_town at 08:00 just before the sanatorium breakfast; Sat departs (san_depart) | Wed: jog, walk, paper, club, the spur lookout. The meal-before-meal is gone. Sat departs as designed |
| t_zimmermann_levan | 60, night receptionist | Sat: sea_air, shop, sea_air, shop, sea_air at the same promenade (kiosk at 12:30/13:09/13:57) | still a lot of promenade (the nearest outdoor spot to a man who sleeps by day), but market, the fair and a meal break it up |
| t_balogun_padraig | 35, loner (social 0) | Wed evening: eat_out, coffee, eat_out at W1-U07 | island walk, the library, benches, the sports hall. eat_out is still 3-4 a day (hunger model) |
| t_mensah_inigo | 29, artist (social 1) | Wed: swim_look at beach_4 twice running; play_club twice | coffee, swim, the diner, the academy square, the club. Several beaches and cafés, no repeat at one place |

## What was mechanical (base numbers, from `run.sh alive`: 8 busy outdoor spots, 50 m view, the hero at one)

1. **Synchrony.**
   - On Wednesday morning 97 people left home in one minute (07:57; eat_home and rest_home end together).
   - At the cinema spot, 75% of those in view started something in the same minute (the station shift change at 14:46).
   - Same-activity ends outside home came in spikes of 66, 40 and 39 on one minute.
   - Strolls bunched at 17:30: the stroll plan clamped to it.
2. **Standing for nothing.**
   - A person at a talk activity with nobody to talk to stood up to 39.7 min (t_tulegenov_priya chat).
   - With no manner and nothing looked at, 7.5 min.
   - A huddle joiner whose huddle had broken up walked to it for an hour.
3. **Reactions.**
   - In a drizzle everybody outdoors jogged (100%), including 1433 looks of old people running.
   - Umbrella holders didn't matter.
   - Dusk is handled by data and the window lights.
   - Meets and nods in view were ~0.05 and ~0.03 per person-hour, the same now.
   - Notice of the hero is rare (~0.03-0.04): it needs the hero to move (manners side).
4. **Repetitiveness.**
   - Max repeats per person per day: 56 (t_tulegenov_priya shop_town).
   - 16.6% of starts were the same activity at the same place as the last (sit_bench 1722, shop_town 655).
   - The playground for 4 hours alone; sea_air 8 times.
   - A grocer took a "break" every 30 min (FoodKind didn't include shop).
   - A delta kite flown in 7 m/s at the pier, because P-PIER is roofed and the wind check sat inside the open-air block.

## What changed (PeopleSim.{h,cpp}, PeopleDays.cpp, PeoplePursuits.cpp; existing behaviours and data only)

- **Own clock**: HourShift by chronotype (lark −0.35 h, owl or night +0.4 h, ±0.25 by key). It applies only to free
  outdoor activities with no set hours.
- **Setting off**: SetOff by Nerve and Tidy (0.17-0.45 h instead of 0.3 for all). A duty of 2 h or more ends 1.5-7.5 min
  late, by key, day and calm.
- **Variety**: the last four free outdoor activities are remembered, and SoonAgain applies a fading penalty: same place
  more than another place, the curious more, short errands hard for 3 h.
- **Stroll plan** spreads 17:30-18:15. Sunrise and sunset linger by curiosity.
- **Lone talk** rethinks after 5-12 min (Social). A stale huddle joiner drops the huddle after 30 min.
- **Rain**: brisk walk past a drizzle. Running grows with wetness and Nerve; umbrella holders seldom run, kids more
  often, 65+ never. Umbrella holders keep strolling in a drizzle (no rain kick, softer rain penalty).
- **Meals**: no home meal the next duty would cut short. Free time is filled up to the duty. A shop's seller eats in
  the shop.
- **Wind** check applies on roofed places too (P-PIER).

## Numbers (run.sh alive, base → now)

| check | bar | base | now |
|---|---|---|---|
| out of their homes in one minute | ≤ 45 | 97 | 33 |
| same-minute starts in view of a spot (12+ in view) | ≤ 50% | 75% | 44% |
| one outdoor thing a day, max | ≤ 15 | 56 | 14 (vetrov_gordey sit_mayak: the lighthouse keeper on his island) |
| same thing, same place, straight again | ≤ 2% | 16.6% | 1.2% |
| alone at a talk activity, longest | ≤ 15 min | 39.7 | 13.5 |
| still with no manner and nothing looked at, longest | (reported) | 7.5 min | 6.0 min |
| greetings in view | > 0 | 206 words, 99 nods | 185 words, 104 nods |
| downpour: react within 5 min | ≥ 60% | 213/213 | 192/192 |
| old people running in rain | 0 | 1433 looks | 0 |
| downpour runners | ≥ 15% | 100% | 25% |
| drizzle runners | ≤ 60% | 100% | 3% |

Base fails 7 checks; now all pass.

## Still mechanical (not fixed here)

- eat_out 3-5 times a day for some (Beridze, Balogun, Hanna on Wednesday). This is the hunger/needs model, not
  variety.
- rest_home/eat_home churn at home (invisible, but it fills the stories).
- The lighthouse keeper sits at sit_mayak 14-15 times: an island with nothing else.
- After school all kids pick kites.
- Wednesday eat_home spikes at 07:35/07:50 (indoors).
- Lee Brandon with a cold still goes to his watch_starlings duty.
- Kowalski shops 4-5 times (likes shop 0.62 plus the pension).

## For others

- **Manners layer (PeopleManners)**:
  - Do bUmbrella people actually get the Umbrella manner in rain? The sim now keeps them strolling in a drizzle on
    the assumption that they open one.
  - Notice of the hero is rare while the hero stands still.
- **Data**: P-PIER is flagged roofed (bIndoor).
- **External actors**: restaurant waiters and cooks stand 12 h (they are presented externally).
- **Designed beat**: post_wait (3 h) is a story beat.
