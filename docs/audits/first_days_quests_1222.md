# The first three game days, played by the quest follower (Round 16, 2026-12-23)

Branch `interact-1222-r16p` (from `interact-1222-r15`, head 08e6ab6d). Tool: `tools/firstdays/` (shared driver
`firstdays.py`, player hook in `README.md`; this player `quests.py`; the wanderer's `wander.py` and the bird player's
`birds.py` are other agents' files on top of this branch).

## The player and the model

ONE WHO FOLLOWS QUESTS: from a new game (Tue 2026-10-20 16:00, 100 roubles, the clothes, 5 handfuls of feed, quest
`awakening` at the club computer) he always does what the journal says next, takes every quest offered (a person met
within 20 m whose talk starts one; a building entered whose visit starts one) and buys what a quest asks for, at the
nearest open seller he can pay, inside the journal's marker first. Bed 23:00-08:00. Two runs:

- `--player quests` (all offers taken) and
- `--player quests:Focused` (no offers: awakening, its four children and what buildings start on the way).

What the driver reads (all from the game's data and code, nothing invented): the quest engine mirror
(tools/questsim/engine.py), interiors.json things (hours, days, needs_staff, price, give, shop goods, topics, games,
read), the plan's staff shifts (city_plan.json through tools/city/interiors.py `places()`), people's duties
(people.json, townsfolk.json; activities.json pose "hidden"/away = cannot be talked to), counters.json (people who
sell while at a duty: Olya's guide, Aslan's cheese, Tanya's Gastronom, Valentina's corn, the diner), the soda machines
(VendingMachine.cpp `Drinks`, the club hall's and the plan's street machines), the station lobbies' machines
(lobby.json stock by vestibule style), the owner's booth (BoothOwner.h prices), the cable car (network.json), the hero's
run speed (HeroCharacter.h). Things outside the map frame (the motor ship, the Far Light) are left out: only a cruise
gets there.

Not modelled, so never counted as done: the birds' real trust (a feeder visit is a fixed 25 min, a tame 90 min, daylight
8-17: crude, the bird agent owns it), residents' free time (only duties place a person), weather, festivals, the
camera's frames (`photo`), the radio, letters, rounds, the corvids, the LAB-2 terminal (`aton_*`), the lighthouse's
weather log (code `read lighthouse_log`), `play_tune`.

## The three days, hour by hour (condensed)

### Focused follower (no offers)

| when | what he does | purse |
|---|---|---|
| Tue 16:00 | leaves the computer, talks to the owner at the booth, out of the door, to the upper station (awakening done 16:04); explore: beach, lower station, Academgorodok, promenade (+50) | 150 |
| 16:10-16:25 | soda: a Baikal at the beer bar (-18); Sorokin on his bench (waxwing); the bird guide: Olya is not at the Academgorodok desk on a Tuesday, so the capsule library in town (-60); dried rowan at the Gastronom (-25) | 47 |
| 16:30-16:46 | owner_supper: the owner asks; cheese braid at Aslan's tent (-25); the club machine's Baikal is 25 and he has 22: the beer bar's (-18); supper delivered (+60) | 64 |
| 16:46-16:51 | town_road: lookout, descent, bridge, stele, gate, square, bread at the market's bakers' row (-9). All four of awakening's children but the waxwing are done by 16:51 | 55 |
| 16:53-18:20 | the promenade units and the department store start quests on entering (unit_*, photo_strip, store_errand...): one-minute stamps and looks, +20..+40 each; the feeder at the market (the Gastronom's is 80, he has 79: -75); feeder up in the rowan grove at 18:05 | 24-54 |
| 18:20-24:00 | library_day, library_1968, city_tour, cinema_night (-30), wave_loco, Olya at the club in the evening (overdue_journal) | 134 |
| Wed 08:00-12:30 | the waxwing comes and is tamed (crude), called to Sorokin (waxwing done 10:02); autumn_count at the Academgorodok feeder | 134 |
| 14:00-21:00 | clinic, sanatorium, Wave department store quests; overdue_journal finished at the club in the evening | 397 |
| 21:00-23:00 | idle: what is left waits for the code (LAB-2) or a weekend | 397 |
| Thu 08:00-11:00 | sanatorium course and cure | 555 |
| Thu 11:00-23:00 | idle all day: jam_contest (Fri-Sun), library_diary.hour (Sat-Sun), lab_duty (LAB-2 terminal, code) | 555 |

### Full follower (every offer taken)

Day 1: seven club regulars each offer a quest at once (16:04-16:22: sparrow_hello, tq_saturn, tq_request, tq_round,
tq_square, tq_lullaby, tq_water) and Aslan and Nao at the door (tent_neighbours, tq_card); at the Academgorodok three
more (crow_gift, painter_views, tq_reel). By 23:00 19 quests are done. Day 2: 08:00-16:00 the waxwing, the sanatorium,
the promenade units; the camera bought on day 2 at 16:44 (-240, purse 23). Day 3: clinic, autumn_count at the feeder,
the lab's lunch, soda_science; idle from 19:24 to bed and 15:17-16:47 (the journal holds only weekend steps and steps the
model cannot play). 59 quests done, 12 active at the end.

Per-hour rows: `python3 tools/firstdays/firstdays.py [--player quests:Focused] --hours` (money in/out, purse, idle
minutes, the step he works on, whether it can be done that hour and why not, prompts within 3 m).

## Money

| | day 1 in / out | day 2 in / out | day 3 in / out | purse at 22:00 day 1 / 2 / 3 |
|---|---|---|---|---|
| focused | 340 / 306 | 370 / 107 | 170 / 12 | 134 / 397 / 555 |
| full | 255 / 196 | 420 / 501 | 490 / 235 | 159 / 78 / 333 |

The biggest purchases: camera 240 (tq_square), feeder 75-80, bird guide 60, magazine 40, diner soup 40, head lamp 40
(night_signal). The early purse is tight on day 1 (4 roubles at 16:38 in the focused run, after the guide, the rowan
and the supper) and loose from day 2 on: the purse then only grows, and on day 3 the focused follower spends 12.

## Findings

1. **waxwing.get_guide (shut, day 1).** Sorokin's prepare log sent the player to "the Academgorodok's library" for the
   guide; it is sold there only while Olya works the desk (counters.json `girl_b`, Wed-Sat 10-15). The game starts on a
   Tuesday: on day 1 the marked place can never sell it. The capsule library in town (library_desk, Tue-Sun 10-20) and
   the bookshops sell it too, but nothing said so. FIXED (log).
2. **overdue_journal.hear_olya / give_issue (marker shut most hours).** Olya is at the library 20 hours a week, at
   the club in the evenings; the ask log gave only the library hours (the return log did say "the club in the
   evenings"). FIXED (ask log).
3. **overdue_journal.ask_lev (wrong hours).** The visit log said Lev Zotov is around the yard "in the evening and at
   weekends"; his only visible duty is yard_evening 17:30-19:00 (people.json; work_lab is hidden). The follower waited
   from 20:27 to 17:29 the next day. tq_log's own log already says "from half past five, for an hour or so". FIXED.
4. **town_road.buy_bread (shut at the hour).** The objective named only the market's bakers' row (7-18); a player who
   reaches Sun Square after six on day 1 (any other quest first, or the walk taken late) finds it shut, while the
   department store next to it sells bread till 20. FIXED (objective line, kept short for the journal).
5. **Day-1 purse.** The waxwing kit is 165 (guide 60, rowan 25, feeder 80 at the Gastronom) against 100 at the start +
   50 for `explore`; owner_supper asks 50 and pays 60 only after. A player who goes straight for the waxwing can buy it
   only after the promenade's small quests pay. Not a stuck state: within day 1 both followers afford it. For Dima.
6. **tq_square's camera (240) on day 1.** Offered by Yamada at the club at 16:16; the log says it is dear. Affordable
   on day 2 afternoon for the full follower. Designed; For Dima.
7. **Money piles up from day 2.** Rewards of +20..+90 for one-minute stamps and looks (unit_*, library_*, wave_*,
   sanatorium_*), little to buy that a quest asks for: 555 in the focused purse on day 3 with 12 spent. For Dima.
8. **The journal runs dry on day 3.** Focused: Thursday 11:00-23:00 idle; full: 15:17-16:47 and 19:24-23:00. What is
   left waits for a weekend (jam_contest Fri-Sun 11-16, library_diary.hour Sat-Sun 11-13, yard_seasons Sun 15-17) or
   for steps the model does not play (radio, letters, photos, rounds, the LAB-2 terminal). Real players are slower, and
   the wanderer's barks/boards should fill such evenings: For Dima, and for the wanderer's report.
9. **Seven offers at once in the club on day 1.** Every regular at a club seat has a talk-start quest (sparrow_hello,
   tq_*), all reachable in the first 20 minutes; with awakening and soda the journal holds ten quests before the hero
   leaves the building, twelve at the door (Aslan, Nao). For Dima.
10. **Prompt density at quest steps.** Of 116-120 steps done at a thing, 72-78 have 4 or more other E prompts within 3 m;
    the worst: the sanatorium's treatment room and pump room (13-20 others: couch_a, treat_scales, pump_room,
    pump_checkers), the open flats of P-T1H1 (cube flats, 14-18) and P-T3H2's Brandt flat (17), the clinic's
    checkup room (13). Told by the report, not asserted (interiors' density, not quest data). For the interiors owners.
11. **Hint markers that are only regions.** The have/buy steps of the waxwing and hot_corn are marked "academ" (70 m)
    while the market also sells their items: fine (the marked seller is open most of the day; the log gives the hours).
    tent_neighbours.eat_pie is marked at the upper station, where the lobby's coffee machine sells the pie (18):
    consistent once the lobby machines are read.

## Fixes (data, ru/en/ja)

- `quest.waxwing.prepare.log`: Olya sells the guide Wed-Sat 10-15; on other days the capsule library in town has it.
- `quest.overdue_journal.ask.log`: ... and in the evenings she is at the club.
- `quest.overdue_journal.visit.log`: Lev Zotov sits in the yard from half past five for an hour or so (not "evenings and
  weekends").
- `quest.town_road.buy_bread.obj`: Buy bread (the market; after six, the department store).

All in `unreal/Lyudmilovsk/Content/Localization/quests/strings_{ru,en,ja}.json` (hand-written quest words; not voiced:
gen_voice voices only `line.*`).

## For Dima (pacing, prices, rewards: not changed)

1. **Day-1 purse vs the first bird quest.** Waxwing kit 165 vs 100 + 50. Recommendation: let Sorokin lend the guide
   (a reward item on `waxwing.find`, the library sale stays for the others), or start at 150; either keeps the feeder
   and the rowan as the player's first real purchase.
2. **Money from day 2 on has little to go to.** Recommendation: halve the roubles of the one-minute visit quests
   (promenade units, library_*, wave_*: +20..+40 for a stamp) or give them a small item/stamp instead; keep the money for
   quests with an errand or a purchase in them.
3. **Seven club offers in the first twenty minutes.** Recommendation: let the regulars offer their tq_* quests from
   day 2 or after `explore` (a condition on their offering line), so the first evening is the owner's supper, the road
   to town and the waxwing.
4. **Weekend-only steps taken on a Tuesday** (jam_contest.taste, library_diary.hour, yard_seasons.listen): the quests
   start on day 1 and sit in the journal until Friday-Sunday. Recommendation: start them on a visit only from Thursday
   (or say "at the weekend" in their first log line, which some do).
5. **The camera at 240** on day 1 (tq_square). Recommendation: keep; the log says it is dear. If the first evening is
   to be lighter, Yamada's quest could wait for day 2 with the rest of the regulars (3).

## Checks

- New suite rows (tools/run_all_suites.sh): `firstdays.quests` (the full follower: awakening done on day 1;
  explore, owner_supper, town_road done on day 1; no quest-asked purchase the purse still cannot pay at the end of
  day 2; no awake stretch over 3 h with nothing the journal can do on days 1-2) and `firstdays.quests_focused` (the
  same asserts, idle not asserted, plus every hint/shut finding explained in
  `tools/firstdays/quests_focused_allow.json`; a stale entry fails). Planted faults: the market and the department
  store opening 7-8 only -> the focused row fails on town_road.buy_bread; an allow entry no longer raised -> stale.
- interiors.py --check: check ok. quest_audit: 0 errors, 4 warnings (as on the base). questsim: all ok (17 checks).
  check_quest_walk: all ok (8 checks). check_localization: 3 languages, 0 problems. citysim: 925 passed, 0 failed.
  firstdays rows: PASS both.

## Must be seen in the engine

- New game, take Sorokin's quest on a Tuesday evening (day 1): the journal's prepare log names Olya's hours and the
  capsule library; buy the guide at the capsule library's lending counter (P-LIBRARY), T.
- overdue_journal: the ask and visit logs read naturally in ru/en/ja in the diary's quest page; Lev Zotov is on
  academ_bench_1 at 17:30.
- town_road after 18:00: the objective line fits on one line in the HUD tracker in ru/en/ja; the department store
  (P-STORE, grocery counter) sells bread.
