# The first three days, player 3: ONE WHO WANDERS (round 16, 2026-12-23)

Branch `interact-1222-r16w` from `interact-1222-r15` (08e6ab6d). Data only, no C++. The player leaves the club at 16:25 on
Tuesday 20 October 2026 (UGameCalendar's start), ignores the journal and walks wherever looks interesting: the nearest
thing he has not seen yet (an open building first, then a map place, a spot, a machine, whoever is about), pressing E on
what offers itself, talking to whoever is near (the story's people where their schedule puts them; one townsperson at
every town stop, asking every topic offered), riding the cable car when a cabin comes in, sleeping in his room at the
club from 23:30 to 8:00. Tuesday, Wednesday, Thursday: the weekend fair is shut all three days.

The driver: `tools/firstdays/wander.py` drives itself. The shared driver (`tools/firstdays/firstdays.py`, branch
`interact-1222-r16p`) had not been pushed after more than 75 minutes, so I did not merge it. `strategy()` in wander.py
returns the wanderer (`next_stop(pos, day, hour)`), ready for that driver's hook once it lands. Everything is read fresh
from the game's data: city_plan, interiors (things, acts, hours, shops, texts, topics), map.json, quests.json (the
quests a visit, a reach or a talk starts), people.json and people_places.json (who is where at what hour),
npc_dialogue.txt, town_barks.txt (the lines said aloud, and the answers in a talk) and every strings_en table.

    python3 tools/firstdays/wander.py            the walk, the tables below (markdown)
    python3 tools/firstdays/wander.py --log      the walk stop by stop
    python3 tools/firstdays/wander.py --why kites    every line met that points at one activity
    python3 tools/firstdays/wander.py --check    the suite row firstdays.wander

## The walk, condensed (after the fixes)

| when | where | what was there |
|---|---|---|
| d1 16:00-16:25 | the club | the start: 13 people to talk to (the owner at the booth, the regulars after school and work), the front-door board, quests `awakening`, `soda`, `birds` |
| d1 16:25-17:00 | club door, the cheese tent (Aslan Khuazhev, 10-20), down to the brook's mouth | the Beach halt's train seen from the forecourt above it (hourly, within 150 m), the first map places |
| d1 17:00-22:30 | promenade south end: Seagull café, Rentals, Kiosk 1, Dumpling bar, Souvenirs, House T1-3, Kiosk 2, a soda machine, the Beer bar, the Amber restaurant | 30-70 E prompts open in every hour; a townsperson at every stop until 22:00 |
| d1 22:30-23:30 | House T1-4 (its hall is open), the yacht school's shed | nobody about after 22:00, but the houses' halls stay open |
| d2 08:00-09:45 | the alley, the cable car down, the Academgorodok: library, yard, corn stall, Grocery No. 7, the lab gate | the story's people at work: 7 at the lab gate at 9:30 (Zotovs, Belov, Li, Valiev...) |
| d2 09:45-18:00 | the clinic, the market, the promenade's middle: repair shop, rentals, fish shop, kiosk 3, café, pasty bar, book stall, barber, photo studio, bakery | the day's busiest stretch: 30-190 open things an hour |
| d2 18:00-23:30 | Houses T1-1/T1-2, the diner, both commune houses, T4-1, the capsule tower, the Bridge house, the Unité | evenings in the houses' halls: talk until 22:00, then nobody |
| d3 08:00-10:00 | the cliff stair, the beach under the cliff, the wreck, the belvedere, back to the promenade | the train again; nobody to talk to until the fish shop at 8:50 |
| d3 10:00-23:30 | the town beach, both lifeguard towers, the promenade's north half (the second and third copies of the units), kiosks 4-6, House T1-5, the school, the Cog club, the cube houses | never more than 20 minutes without something open |

82 stops, 62 buildings walked into, 11 map places reached, 59 quests given on the way (most by walking into a building:
`home_*`, `kiosk_*`, `library_*`...), 2550 lines met.

## Idle stretches (over one game hour with nothing open and nobody to talk to)

None. Two short empty hours are worth knowing about (see "For Dima"):

- **8:00-9:00 on day 2 and day 3**: he wakes at 8 and leaves the club. Nobody there is up: the owner wakes at 10:30,
  Nao is at the door from 10:00, the cheese tent opens at 10:00. On the coast walk nobody is about until the promenade.
- **After 22:00 every night**: the townsfolk go home (their talks stop at 22:00), but the houses' halls stay open
  around the clock, so the walk has things to press and nobody to talk to until bed.

## Prompt crowding

All of a building's things open now, on one floor. "Within 3 m" is the brief's count. "In one aim" is what really
competes: he stands 1 m in front of a thing at eye height and aims straight at it, and these are the other things the
game's own pick (`CityThingsModel.h` `Score1`: reach 260 cm, the cone's slack by kind) also lets through. "Stolen" means
a thing he aims straight at loses the pick to another one. Nowhere did that happen.

| building | within 3 m | in one aim | aimed at | also passing the pick | stolen |
|---|---|---|---|---|---|
| P-T5H1 Capsule tower 2 | 27 | **7** | capsule_desk_chair | drawer, lecture, phone, porthole, sill, study_desk, window | - |
| P-T1H4 House T1-4 (radio studio) | 23 | **5** | studio_desk_chair | dial, guest_chair, logbook, morse, window_west | - |
| P-CLINIC Clinic | 18 | 4 | therapist_pad | doctor_talk_0, doctor_chair, lamp, stethoscope | - |
| P-KIOSK6 Kiosk 6 | 17 | 4 | k6_keyboard | clocks, radios, watch, paper_rack | - |
| P-T1H2 House T1-2 | 15 | 4 | flat_compass | chronometer, postcards, sextant, ship_bottle | - |
| P-KIOSK2 Kiosk 2 | 14 | 4 | stop_switch | cone_sign, crate_seat, thermo, stop_stamp | - |
| P-LIFEGUARD1/2 | 23 | 3 | deck_binoc_w | first_aid, flask_tea, lookout_chair | - |
| P-KIOSK3, P-UNITE, repair shops, barbers | 7-13 | 3 | | | - |
| every other building | 4-22 | 0-2 | | | - |

Every bus-stop kiosk has 11-17 prompts within 3 m: the kiosk's whole stock is within arm's length. That is the
kiosk's design, and the aim tells them apart (at most 4 in one aim, none stolen). Only the capsule and the radio studio
go over 4. They are allow-listed (`tools/firstdays/wander_allow.json`, with reasons) because they are rooms about 2.5 m
across, packed by design. Spreading them is a building export, not data I own: see "For Dima".

## Discoverability: what points at each first-days activity

"Pointers" counts lines met in three days **elsewhere** than the activity's own place. It counts a board line, a
prompt, a page of a text read, a shop's shelf, a story person's line, a quest he was given, a map marker reached, a
line said aloud near him, an answer in a talk, or a sight (the train from the shore). An answer the game picks at
random from a set counts as its share (1/lines in the set). "Walked in" means he went in or stood there himself.

| activity | before | after | how it is pointed at now (after) | walked in |
|---|---|---|---|---|
| the owner's booth (T) | start | start | the club is where he starts; the owner is at it | club |
| Grocery No. 7 (Academgorodok) | **0** | 1.9 | the autumn answer "Rods and bait: the fish shop... or Grocery No. 7" | yes |
| the market hall | 13.5 | 10.8 | the paper's page two, tc_town "the market in the morning" | yes |
| the department store | 10 | 10 | the paper, the store directory board | no |
| the bus-stop kiosks | 8 | 8 | asks at counters, quests, the paper | yes |
| the cafés | 15 | 15 | the paper, boards, talk | yes |
| the Amber restaurant | **0** | 1.9 | the autumn answer "Dine at the Amber on the embankment once" | yes |
| the diner | 4 | 4 | the dumpling bar's "for fish soup go to...", quest `lab_lunch` | yes |
| the cinema (Rassvet) | 8 | 8 | the paper's culture page | no |
| the library | 15 | 6 | asks, quests `library_*`, talk (before: also the library's rules wrongly hung in 15 other rooms) | yes |
| **kites** | **0** | 1.9 | the autumn answer "A sea wind means kites on the beach. The toy shop in the Wave house sells them"; Ivan Korneev's kite hint now in his second talk | toy shop shut when he passed (22:45) |
| fishing | 10 | 11.7 | the kiosk wallpaper, quests, rods on shelves, talk | yes |
| the film camera | 8 | 8 | the photo studio's samples, the Streamer ("you're on camera") | yes |
| the allotment | 1 (a seedling on a market shelf) | 2.7 | the autumn answer "The commune house has allotments behind it" | yes (evening) |
| children's yard games | 2 (the school's own hopscotch) | 3.3 | a kid's answer "After school we play hide-and-seek in the yards" | yes |
| chess, dominoes, table games | 37 | 37 | prompts everywhere, the paper, boards | yes |
| small jobs | 1 (a school quest) | 2.9 | the autumn answer "Short of money? Look at the Help wanted sheet in the commune house" | yes |
| the paper and post rounds | 1 | 1 | quest `tq_round` (Guy_a at the club) | yes |
| feeding birds | 6 | 6 | quest `birds`, shelves, lines said near him | yes |
| the cable car | 44 | 42 | everywhere | yes |
| the sea railway | 4 (the sight only) | 5.9 | seen from the shore below the club; the autumn answer "Below the club's cliff is the Beach halt" | no |
| the beach hire | 13 | 14.7 | the rental boards, the tariff, the cafés' mugs | yes |
| the soda machines | 9 | 9 | quest `soda` at the start, the machines' prompts | yes |
| postcards, the postbox | 49 | 49 | everywhere | yes |
| the town paper | 28 | 28 | every kiosk | yes |
| the beach | 16 | 19 | map, talk, boards | yes |
| the pier, the lighthouse, the sanatorium | 15-20 | 15-19 | boards, the paper, quests | no |
| the evening dances | 7 | 7 | the promenade board, the paper | no |
| the pianos | 1 | 2.9 | the autumn answer "There's a piano on the stage at the Vaults hall" | the school's |
| the weekend fair (Fri-Sun) | 4 | 4 | the paper, talk; not first-days | no |
| the bicycles | 28 | 28 | the rentals, the club door | yes |
| the yacht school | 0 | 0 | not first-days (an outing); left | yes (shut) |
| birdwatching | 8 | 8 | quest `waxwing` (Sorokin), the hide's prompts | no |

The check: every first-days activity has pointers worth at least 1.0, or is at the start (the booth). Before the fixes
three failed (Grocery No. 7, the Amber, kites). Four more stood on one weak line each: the allotment (a seedling on a
shelf), jobs (a school quest), the piano (one hobby answer) and the yard games (the school's own hopscotch).

## Fixes (data only, ru/en/ja)

1. **Barks (`tools/barks/lines/18_townchat.txt`)**: `tc_town_autumn` (months 9-11) is a new set of answers to
   "What's worth seeing round here?". It names the kites and the Wave's toy shop, the Beach halt and the train to the
   island, the commune house's allotments, its Help wanted sheet, rods at the fish shop or Grocery No. 7, the Vaults
   hall's piano and the Amber. A kid's answer `tc_town_young.3` tells of hide-and-seek in the yards after school. By
   the game's pick (weight x (1 + 0.5 x conditions)) an adult asked in October now gets the autumn set 3 times in 5.
   Built by build_barks.py; lengths are within the bubble (ru 62-88, en 67-95, ja 27-37).
2. **Dialogue (`Content/Dialogue/npc_dialogue.txt`)**: Ivan Korneev's kite hint ("The Wave sells ready-made ones...
   come by, I'll teach you") was the fifth of his `again` lines, so a player heard it on the sixth talk. Now it is the
   first `again`, his second talk.
3. **Boards (`tools/city/content/strings/boards.json`, `stories.json`)**: every board of the topic "rules"
   (`look_rules`) showed the **library's** rules ("Books are lent for 14 days...") in 15 other rooms: the boat rentals,
   the repair shops, the beer bars, the Wave, the Bridge house, the capsule towers, the market and the sanatorium.
   `city.look.rules.1-5` are now house rules that fit any room. The library keeps its own five as
   `city.look.librules.1-5`. The line count is unchanged, so a saved rotation index stays valid.
4. **Check (`tools/firstdays/wander.py`, `wander_allow.json`, suite row `firstdays.wander`)**: the three-day wander
   with these asserts: every first-days activity pointed at (at least 1.0); no stop with more than 4 prompts in one aim
   unless allow-listed; no idle stretch over 2 game hours; no stop (other than sleep) longer than 3 hours.

## For Dima (how the game is meant to feel: not changed)

1. **The promenade repeats itself.** Its 32 units are 6 kinds (café, fish shop, rentals, repair shop, dumpling bar,
   souvenirs...) laid out 5 times over. A wanderer spends most of day 3 walking the second and third copies, and the
   same acts say the same lines (the Seagull café's cat, the repair shop's ledger, the rental tariff). *Recommendation:*
   give the copies a line or two of their own (the copy's number, its own regular), or give the north stretch other
   kinds of unit.
2. **The morning at the club is empty until 10.** He wakes at 8, and nobody in the club or at its door is up (the owner
   wakes at 10:30, Nao and the cheese tent start at 10). *Recommendation:* leave it if the quiet morning is meant.
   Otherwise one early regular (the fisherman Crowd_11 is up at 5:30) at the club's door for coffee at 8.
3. **Job hours on Tuesday.** On day 1 (a Tuesday) only the café's ice-cream scoops (8-21) and the pier's night watch
   (18-7) take help. The kiosk papers, the lifeguard tower and the cinema's tickets are Wed-Sun, and the market's
   crates Saturday only. A player who reads the new Help wanted pointer on Tuesday evening can work only at the café.
   *Recommendation:* keep it. If the first evening should offer a second job, open the cinema's ticket job on Tuesdays.
4. **Kites depend on the wind.** The town's kites are flown only at wind 3-13 m/s, 11:00-18:30, and the toy shops shut
   at 20:00. On a calm first day nothing shows kites except talk. *Recommendation:* a kite in the Wave toy shop's
   window, or a line on a promenade board on windy days.
5. **Two rooms are packed.** The capsule tower's study (7 prompts in one aim) and the radio studio in T1-4 (5). Each
   wins its own pick when aimed at straight, so none is unreachable. *Recommendation:* in the building export, spread
   the porthole/sill/window trio of the capsule by 30 cm, or merge the sill and window into one thing.
6. **The evening after 22:00.** The houses' halls stay open around the clock, so the wanderer can press things until
   bed but has nobody to talk to. *Recommendation:* nothing, unless the town is meant to feel shut at night (then the
   halls' notice boards could keep 24 h and the rest close at 23).

## Checks run

| check | result |
|---|---|
| `python3 tools/firstdays/wander.py --check` (and the suite row `firstdays.wander`) | ok |
| `python3 tools/city/interiors.py --check` | check ok |
| `python3 tools/city/quest_audit.py` | 0 errors, 4 warnings (as on the base) |
| `python3 tools/check_localization.py` | 3 languages, 32120 keys, 0 problems |
| `python3 tools/check_unused_lines.py` | 0 errors, 23 allowed |
| `python3 tools/check_event_wiring.py` | 0 errors |
| `python3 tools/check_quest_talk.py` | 0 problems |
| `python3 tools/check_data.py` | 0 problems |
| `python3 tools/barks/build_barks.py` | 1180 sets, 3079 keys, no PROBLEM |
| `tools/barksim/run.sh` | the file, the three languages, the bubble lengths ok; the town day needs the LFS animal grid (not in this box) |
| `tools/townchatsim/run.sh` | 1 failure, the same on the base: "every townsperson's given name has its forms (922 of 926)" |
| `tools/citysim/run.sh` | 925 passed, 0 failed |

## Must be seen in the engine

- **A talk in town, October**: E on any adult on the promenade, then "What's worth seeing round here?". Three times in
  five it should be one of the seven autumn answers: kites at the Wave, the Beach halt, the allotments, Help wanted,
  rods, the Vaults piano, the Amber. A kid or a teen sometimes tells of hide-and-seek after school.
- **Ivan Korneev** (the Academgorodok yard, 15:00-17:30): the second talk is the kite hint.
- **The Rentals on the promenade** (W1-U03, 9-20): E on the rules board reads "Rules. 1: Wipe your feet...", not the
  library's rules. **The library** (P-LIBRARY): its rules board still reads "Library rules... Books are lent for 14
  days".
