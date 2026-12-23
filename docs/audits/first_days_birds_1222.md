# The first three days of a player who only feeds birds (round 16, 2026-12-23)

Branch `interact-1222-r16b` from `interact-1222-r15` (08e6ab6d), with the shared driver `interact-1222-r16p` merged
(fast-forward to 005ba8d4). No C++ of the game was touched. The bird feed balance is unchanged (Dima, 2026-11-01): every
number below is what the game does today, and the suite row locks it.

## How it was played

`tools/firstdays/birds.py` is a player for the shared driver (`python3 tools/firstdays/firstdays.py --player birds`). Two
passes:

1. **The route** (the driver: clock, run speed and cable car, the quest engine, sellers' hours and prices from
   counters.json, BoothOwner.h, VendingMachine.cpp). The player: the computer, the owner, the club door, the beach; day 2 the
   door at 8, the cable car down, the grocery (feeder, feed), a feeder by the grocery, the library (guide), the town square,
   the promenade, the feeder again, home by the booth; day 3 the door, the beach, the bird hide by the reeds, the feeder, the
   library, the door till dusk. Bed at dusk (17:15; sunset is 17:24-17:28 these days), up at 8.
2. **The birds** (`tools/firstdays/birds_days.cpp`): the game's own bird life (`Private/Birds/BirdSim.cpp` and its
   siblings, built as tools/birdsim does), set up as the game sets it (the bench's setup: seed, migration, wires, a fifth of
   the small birds round the club door), on the real dates (2026-10-20 = day 293, each day's sun), stepped 0.25 s while the
   player is out and 0.5 s while away, the player stood at each stay: walks the last ~40 m in at 1.3 m/s with the bag in
   the hand (`bFeed`), stands still; when a bird waits round (`Lure == -1` within 14 m) crouches and holds the palm out
   (`bOffer`, 3 min, then a 1 min rest); ten minutes with nobody at the feed: one handful thrown 3.5 m ahead (G,
   `AddPile`); a bird eating from the palm (`EEvent::Eat` at the palm) is a friend (BirdTame.cpp `Eaten`: one handful) and
   the player is the bird for 4 minutes. At the feeder stays the feeder is put up 1.2 m away and filled (the game's
   `Ready` ramp, `lyud.Feeder.FindHours` 1.5). Money and feed are this pass's: at a seller the player buys bags until there
   are 15 handfuls (at most three, the grocery's sign), the feeder and the guide if the purse allows.

The player is an ideal one: perfectly still, never turns the view. A real player is slower; nothing here is faster than
the game.

Two players were run: **birds** (feed first: a bag whenever a seller is passed) and **birds:SavesForFeeder** (keeps the
start money for the grocery's feeder). ~4 minutes each.

## The three days, condensed (birds, feed first)

- **Day 1, Tue 16:00-17:16.** Leaves the computer, talks to the owner, buys two bags at his window (24 r: 15 handfuls). At
  the club door at 16:06 starlings, great tits and jackdaws come to the bag within minutes; the **first friend is a
  starling at 16:10, after 46 s of the palm** (4 minutes out of the door). Then a great tit (16:14), a jackdaw, a blue tit, a
  robin: five friends, five handfuls on the palm, three thrown. The beach at 17:01: nobody (0.0 birds within 40 m), dusk.
  Bed at 17:16. The `birds` quest (3 handfuls at the club door) is done in the game on the first evening.
- **Day 2, Wed 08:00-16:56.** The machine in the hall (two bags, 30 r), the door (starlings by the hundred, gulls,
  jackdaws, goldfinches, rooks). Cable car down, the grocery at 09:05: **the feeder (80 r) is out of reach, 46 r**; two
  bags (20 r). At the grocery's yard 09:07-11:33: pigeons, starlings, sparrows at the palm. **The guide (60 r) is out of
  reach, 26 r.** The feed is gone by 11:35: the square (0.4 birds within 40 m on average) and the promenade with an empty
  hand till 14:30. Grocery again: still no feeder, two bags with the last 20 r. The booth at 16:56: 6 r, not a bag.
  37 handfuls used, 36 of them on the palm.
- **Day 3, Thu 08:00-17:16.** No feed and 6 r till 09:01, when the beach finishes `explore` (+50 r, the only income of the
  three days; the beach seen on day 1 evening did not count: `explore` starts at the cable car). The hide by the reeds with
  an empty hand (4.2 birds near, nothing to give them). The grocery at 11:04: three bags (30 r); the yard; the guide still
  out of reach (26 r) at 14:02; the booth's two bags (24 r) and the door till dusk. Ends with 2 r and no feed.

**SavesForFeeder** gets the feeder at 09:05 on day 2 (80 r), two bags with the last 20, puts 5 in the feeder and then has
nothing to give for five hours (0 r till the explore money on day 3). 18 friends instead of 46. Never the guide.

## Feed and money

| day | player | out, min | feed start | bought | used (palm / thrown / feeder) | left | money start | spent | earned | end | refused |
|---|---|---|---|---|---|---|---|---|---|---|---|
| 1 | birds | 70 | 5 | 10 | 8 (5 / 3 / 0) | 7 | 100 | 24 | 0 | 76 | 0 |
| 2 | birds | 518 | 7 | 30 | 37 (36 / 1 / 0) | 0 | 76 | 70 | 0 | 6 | 4 (feeder twice, guide, a bag) |
| 3 | birds | 548 | 0 | 25 | 25 (23 / 2 / 0) | 0 | 6 | 54 | 50 | 2 | 1 (guide) |
| 1 | saves for feeder | 72 | 5 | 0 | 5 (5 / 0 / 0) | 0 | 100 | 0 | 0 | 100 | 0 |
| 2 | saves for feeder | 520 | 0 | 10 | 10 (5 / 0 / 5) | 0 | 100 | 100 | 0 | 0 | 3 (guide, two bags) |
| 3 | saves for feeder | 548 | 0 | 20 | 20 (15 / 0 / 5) | 0 | 0 | 42 | 50 | 8 | 1 (guide) |

Prices met: the owner's window 12 r / 5 handfuls (12:00-02:00 daily), the club hall's machine and the lobby machines
15 r / 5, the grocery 10 r / 5 (Mon-Sat 9-19), the feeder 80 r (grocery), the guide 60 r (library, Wed-Sat 10-15), the
binoculars 60 r (the owner). Start: 100 r and 5 handfuls in the hand (`lyud.StartFeed` 5). Income for this player in three
days: `explore`'s 50 r, nothing else (the bird quests that pay, `alley_feeder` 10 r and `wf_keeper` 20 r, are found in
town buildings a bird-only player does not enter; `owner_supper` 60 r + 5 feed is shopping for cheese and soda).

**Can they keep buying feed?** Day 1 yes. From day 2 noon, no: a still player at a busy place uses a handful every 3-5
minutes (one per bird on the palm), 25-37 a day = 60-75 r a day, against 100 r once and 50 r on day 3.

## Trust and friends (birds, feed first)

| species | came to the feed d1/d2/d3 | ate from the palm d1/d2/d3 | best trust d1/d2/d3 |
|---|---|---|---|
| Starling | 13/166/121 | 1/11/4 | 0.58/0.58/0.58 |
| FeralPigeon | 0/24/22 | 0/12/3 | -/0.70/0.65 |
| HoodedCrow | 1/5/9 | 0/4/2 | 0.19/0.55/0.57 |
| Jackdaw | 16/25/21 | 1/2/3 | 0.57/0.58/0.57 |
| BlackHeadedGull | 0/37/23 | 0/4/1 | -/0.57/0.55 |
| HouseSparrow | 0/14/14 | 0/1/4 | -/0.64/0.69 |
| Magpie | 1/1/1 | 0/0/3 | 0.02/0.40/0.55 |
| Robin | 1/0/1 | 1/0/1 | 0.63/0.40/0.65 |
| BlueTit | 2/0/0 | 1/0/0 | 0.65/0.40/0.40 |
| GreatTit | 6/0/0 | 1/0/0 | 0.68/0.40/0.40 |
| Chaffinch | 0/0/1 | 0/0/1 | -/-/0.60 |
| CommonGull | 0/3/0 | 0/1/0 | -/0.55/0.55 |
| Rook | 0/7/14 | 0/1/0 | -/0.55/0.50 |
| WoodPigeon | 0/0/4 | 0/0/1 | -/-/0.55 |
| Goldfinch | 0/12/13 | 0/0/0 | -/0.40/0.40 |
| MuteSwan, HerringGull | 2, 3 | never (over half a metre: `UpdateApproach`) | 0.63, 1.00 |

Friends (distinct birds that ate from the palm): 46 in three days; birds that came to the feed: 423. Palm out 2991 s in
all, **46 s before the first bird ate**. First tame: day 1, 16:10, a starling. Shy species (song thrush, fieldfare,
waxwing, wagtail, heron, cormorant, hawks) never came: the feed only brings the town's birds, as designed. The trust of a
bird that met the player sinks back to 0.40 by midnight (the "used to people" cap) once it has flown up (a flight from the
player takes 40% of it): a friend is a friend in the bird book, not by its trust.

**Bird book (K)** pages by the hand: day 1 five species, day 2 eight, day 3 eleven (13 different in all); species within
35 m on a perch or the ground (what the binoculars, 60 r at the owner, could note): 7, 15, 23.

**Idle stretches** (no bird within 40 m for over an hour at a place the player went to): none. **No bird at the feed for
over an hour**: only where the hand was empty (the square and promenade on day 2, the hide and the door on day 3) or at the
square (0.4 birds within 40 m on average: see finding 4).

## Findings (ranked)

1. **The feed money runs out on day 2 and there is no income for a bird player.** 25-37 handfuls a day at 2-3 r each,
   100 r at the start, 50 r from `explore` on day 3. A feed-first player has an empty hand from day 2 11:35 to day 3 11:04
   except for the grocery's two bags. For Dima (balance).
2. **The kit is out of reach in three days.** Feeder 80 + guide 60 + binoculars 60 = 200 r against 150 r in all. The feed-first
   player gets none of them; the saver gets the feeder and then cannot fill it a second time on day 2. For Dima.
3. **The palm works within a minute** of a still player on day 1 (46 s of palm at the club door; 5 friends on the first
   evening, 46 in three days). It is the documented design (docs/bird_taming.md: "the boldest of the waiting birds comes after
   a minute or two of waiting"), so it is locked as it is, and listed for Dima: it may be quicker than "slow trust" means.
4. **The town square and the promenade have almost no birds** (0.4 within 40 m on average over 2 h at the square, 0.4 at the
   promenade, 11 Street sites there) though residents feed pigeons on the square (activities.json `feed_pigeons`). Bird life's
   population (not feed balance): for the bird life's owner.
5. **The Academgorodok has no garden or tree habitat** within 110 m of the grocery (Street and Roof sites only); in October
   no tit forages on a Street (BirdEcology.cpp GreatTit forage), so a feeder by the grocery gets starlings, pigeons, jackdaws
   and sparrows, and `autumn_count` (peanuts in a feeder at `academ`, then a great tit from the palm `@ academ`) and
   `window_feeder` lean on birds that do not live there. See the probe below. For the bird life's and the quests' owners.
6. **Where feed is sold was not told for the first shop.** The owner's window sells feed cheapest near the start (12 r), but
   `ui.tame.nofeed` named only the machines and the grocery, and the bag's description (the one text a new player surely
   reads: it is in the hand at the start) told F but not G nor where more is had. Fixed.
7. **Where the guide is had was not told outside `waxwing`.** `ui.help.guide` said "once you have it". Fixed (the library).
   Where the feeder is sold: only quest lines; now the bag's description says the grocery has feeders.
8. **`explore`'s beach seen before the cable car does not count**: a bird player goes to the beach on the first evening
   (below the club) before awakening's cable car step; `explore` starts at the cable car, so the beach has to be seen again
   (day 3 here). For the quests' owner (the Round 15 "done before taken" kind).
9. **Olya's waxwing lines say "Just take it"** (`line.girl_b.waxwing_guide.2`) but the desk sells the guide for 60 r and no
   give follows the line. For the quests' owner / Dima (a give at that line, or another line).
10. Day 1 is one hour of daylight (16:06-17:15): fine for a first friend, nothing to fix.

F / G / K / B: the held-feed plate shows `F — offer your palm with feed   G — throw a handful   C — crouch` from the first
second (the bag is in the hand at the start), `ui.help.screen` lists K, `ui.help.guide` B. Covered.

## Fixes (this branch)

| commit | what |
|---|---|
| 6a3b72c9 | `tools/firstdays/birds.py` (the player and its report), `tools/firstdays/birds_days.cpp` (the birds pass), the suite row `firstdays.birds` |
| 1f859ca8 | `ui.tame.nofeed`: the owner's window first; `item.bird_feed.desc`: G, the owner's window, the grocery's feeders; `ui.help.guide`: the Academgorodok library sells it (ru/en/ja) |

## For the other agents (not bird files)

- Quests: finding 8 (`explore` and a beach seen before it starts), finding 9 (Olya's "Just take it" and the 60 r desk),
  finding 5 for `autumn_count` / `window_feeder` (a great tit at an Academgorodok feeder in October).
- Map: no marker says where feed is sold (the club's owner window, the grocery's sign `sign.academ.grocery.sub` "food ·
  bird feed" is the only one, and only once there). A map note on the grocery ("bird feed, feeders") would help.
- Barks: a resident feeding pigeons could say where the seed is from (the owner's window, the grocery).
- Bird life: finding 4 (the square's and the promenade's pigeons), finding 5 (the Academgorodok's habitat).

## For Dima

1. **Feed money (finding 1).** A still bird player uses 25-37 handfuls a day: 60-75 r a day, against 100 r at the start
   and 50 r on day 3. Recommendation: keep the price, and give the bird player a small, slow income that needs the birds,
   e.g. the naturalists' circle or Sorokin paying 5-10 r for a new species in the book, or `birds` (3 handfuls at the club
   door, no reward now) giving a bag of feed. Not cheaper feed: that would make feeding easier.
2. **The kit (finding 2).** Recommendation: the guide comes free with `waxwing` (Olya already says so), the feeder stays
   at 80 r as the bird player's first saving goal.
3. **The palm in under a minute (finding 3).** Today: a bird that waited near a calm player has ~0.40 trust (the "used to
   people" cap, `BirdSim.cpp` PerceivePlayer) and the palm adds the last 0.15 in ~30-60 s, so the first friend comes four
   minutes out of the club door, and a still player at a busy place makes a friend every few minutes. If "slow trust" means
   more than that, recommendation: let the passive cap grow over visits (e.g. 0.25 on the first day a bird meets the hero,
   0.40 from the second), so the first evening brings birds close and onto the ground round the player, and the first one
   on the palm comes on day 2. Not changed here.
4. **`lyud.StartFeed` 5** ("for trying the birds right away... until feed is sold in the game proper"): feed is sold now
   (the owner, 12 r). Keeping it makes the first friend possible before any shop; recommendation: keep it (it is the bird
   player's whole first evening), but decide it on purpose.

## Checks

The row `firstdays.birds` (`python3 tools/firstdays/firstdays.py --player birds --check`, slow, ~4 min, needs
`bird_world.bin`) locks today's numbers (`LOCK` in birds.py) with a margin, so drift in either direction fails it:

| lock | today | locked |
|---|---|---|
| species that come to the feed on day 1 | 7 | >= 2 |
| palm seconds before the first bird eats | 46 | 20 .. 600 |
| friends in three days | 46 | <= 60 |
| handfuls used in a day | 8 / 37 / 25 | <= 45 |
| shy species on the palm | 0 | 0 |
| the first bag on day 1 affordable, nothing refused on day 1 | yes | yes |
| the hints: feed sold where (incl. the owner), F, G, B, K, where the guide and the feeder are sold | all | all |

The brief's example "no tame on day 1" is not today's balance (a still player has five friends on day 1), so it is not
asserted; it is For Dima 3.

Runs: `firstdays.py --player birds --check` all ok (the tables above); `--player birds:SavesForFeeder --check` all ok.
The feeder probe (finding 5; `birds_days` on a hand plan: a feeder by the grocery filled day 2 and 3, 8:30-17:00, plenty
of feed): with **peanuts** the tray had hooded crows 16, jackdaws 8, magpies 2 a day and **no tit**, the palm 74 / 65
birds a day (crows, jackdaws, starlings, sparrows), **no great tit in two days**; with **grain** gulls, hooded crows,
jackdaws, rooks on the tray, 83 / 81 at the palm. (With feed unlimited a still player feeds 65-83 birds a day from the
palm.)

Suites (`tools/run_all_suites.sh --only birdsim,citysim,check_localization,check_data,firstdays`, -Werror): birdsim.test
PASS (267 passed, 0 failed), citysim.test PASS (925, 0), check_data PASS (0 problems), check_localization PASS (32107
keys, 0 problems), firstdays.quests PASS, firstdays.quests_focused PASS, firstdays.birds PASS (239 s, the same numbers as
above: the run is deterministic). `tools/city/quest_audit.py`: 164 quests, 0 errors, 4 warnings (cinema_night,
mineral_water, wfair_weekend: not touched here). `tools/ui_text_fit.py`: 23 widgets, 0 may not fit.
`birds_days.cpp` builds clean with `-Wall -Wextra -Wshadow -Werror` (clang).

## Must be seen in the engine

- New game, keep the bag in the hand, out of the club door: the plate says F / G / C. Crouch with the palm out near the
  starlings and tits on the lawn: the first one should come within a minute or two (this run: 46 s of palm).
- Press F with no feed: "Nothing to offer: bird feed is sold at the club owner's window, in the vending machines and
  at the grocery" (ru/ja the same), not cut off.
- Tab, the feed bag: the longer description fits the inventory's text box in ru/en/ja.
- The help screen: "B — the bird guide (once you have it; the Academgorodok library sells it)".
