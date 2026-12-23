# What residents do where the player sees them most (varied round, 2026-12-23)

Tool: `tools/peoplesim/run.sh watch [weekday [from hours]]` (tools/peoplesim/watch_people.h). It loads the town as the game
does and runs one day from 07:00 for 15 h. The manners update for everyone in view, as the game does for drawn bodies.
Four views: Sun Square, the promenade, the streets (shop fronts, kiosks, stalls, kerbs) and the stations. Every 10 s it
records what people do and who stands there for nothing (still, no manner, nothing looked at, nobody with them). It also
counts who starts the same thing 3 or more times. It only reports; the bars stay in `run.sh alive`.

## What it found (#300 head, days Tue, Thu, Fri, Sat)

- Sun Square: stroll is 57-66% of those at something, with only 13-16 activities. About 31% stand for nothing, mostly
  in stroll pauses (64-69%) and on benches (about 20%).
- Promenade: 34-38 activities, but 33% stand for nothing (stroll, swim_look, sea_air, sit_bench). The same thing
  repeats 76-130 times a day: pensioners fond of the cafe have coffee 5-7 times a day, every hour at another cafe.
- Streets: the benches give 47-68% of the blank time, about 31% in all.
- Stations: almost empty in the people sim (4-21 person-hours a day); station life is HallWalk/station_life's.

## What changed

- PeopleManners Passing: someone still at something (not reading, eating or at a computer, not dozing) glances at a
  walker passing within 5 m in front, by curiosity, with a cooldown. This runs on drawn bodies only.
- manners.json: 5 hand-authored rows for walk pauses and the sea (hands behind the back, looking at the sky,
  shading the eyes in sun, folding the arms in the cold, hands on hips at the sea).
- SoonAgain: a meal or coffee (pose eat) wants a 4 h break at any cafe, and a like no longer softens that. One coffee
  lover now has 4 coffees in the day instead of 7, with a paper, a chat, a walk and stones skipped in between.
- Friends' dates: one evening chat date now meets on Sun Square, by the fountain, instead of at the nearest bench.

## After (same days)

| view | standing for nothing before | after |
|---|---|---|
| Sun Square | 27-32% | 26-28% |
| promenade | 33-34% | 31-32% |
| streets | 31-33% | 29-32% |

Spacing (`run.sh spacing`) is the same or better in every scene: Wednesday evening has 0.47 pairs overlapping
against 0.51, and the Saturday promenade 0.67 against 0.74. The bench (Saturday 16:00, 60 s) is flat: 0.061-0.071 ms
a step against 0.074-0.106 ms on #300. The mannersim per-person cost is 589 ns against 676 ns on #300; that row is red
in the cloud on every branch.

Open: Sun Square is still mostly strolling. More reasons to stop there (a stall, a busker, a notice board) would
need new things or clips, so they were left out of this round.

## Round 2: reasons to stop (Sun Square, the promenade, the streets)

The coordinator's ask was to get "standing for nothing" under 20% in all three views, keeping the sim's cost and the
spacing as they are.

What was added, all built from clips, props and systems that already exist:

- **A busker on Sun Square** (`busk`, tools/town/town_stops.py). A fixed handful of the sociable (`regulars` 0.012), each
  on one weekday of their own (`own_day_only`), plays from 11:00 to 19:30 (21:00 at weekends) in the dry and above 9 C.
  They hold the guitar prop, through the guitar manner of the bonfire circle: a `lead` row now needs the circle's first
  only for a circle activity. The busk "draws", so walkers stop to listen (Onlookers). People watching sway, and clap
  when a song ends.
- **The poster by the stage** (P-PROM-BOARD, the hero's «Афиша у эстрады»). Up to three reading spots
  (S-SQUARE-BOARD) stand clear of the square's other spots, and passers-by stop there for a minute (`read_notice`).
- **People-watching** (PeopleManners Passing). Whoever stands or sits out of doors at nothing in particular looks at
  what goes on in front of them, within 18 m and 75 degrees. In order of pull: a show (an activity that draws),
  a child running about, somebody busy with their hands, a walker (up to 18 m from a bench), people at something on the
  beach below the promenade wall, and the one sharing their bench. Vendors at their stalls watch the street too.
- **A stroll's stop near a show** turns to the show and lasts longer (FWorld::ShowsNow, ShowNear).
- **At the sea**:
  - Gazers amble a few metres along the water between stops (sea_air and swim_look `wander`).
  - Some use binoculars or take a photo on a clear day, or scan the sea with a hand over the eyes. That last one is
    the yacht school's Sail_Watch_Sea clip, which the lifeguard now uses too.
  - Stone skippers stoop for a flat stone.
- **At stalls**: vendors wipe the counter.
- **On benches**:
  - Whoever bought a paper reads it, and whoever has sunflower seeds feeds the birds.
  - In the sun, a hand shades the eyes; in the cold, hands are rubbed together.
- **watch** no longer counts a kite flyer as standing for nothing, because ULyudKiteFlying draws the kite in their
  hands. It also prints how many people-watching looks there were.

Results over the whole day (07:00 for 15 h) on Tuesday, Thursday, Friday and Saturday:

| view | #300 | #308 | now |
|---|---|---|---|
| Sun Square | 27-32% | 26-28% | 15-18% |
| promenade | 33-34% | 31-32% | 18-20% |
| streets | 31-33% | 29-32% | 19-23% |

The streets view is still above 20% on two of the four days. What remains there are lone benches on the promenade
facing the sea, where there is nothing in front to look at (seen in a per-sample dump). A bench chat between
strangers or birds to look at would be the next step, but the people sim has no birds.

A shorter stroll stop when there is nothing to see was tried and dropped: it put more walkers through each other in
`run.sh spacing`.

Spacing (`run.sh spacing`, pairs in each other a look, against #308):

| scene | #308 | now |
|---|---|---|
| Wednesday noon | 0.14 | 0.18 |
| Wednesday evening | 0.47 | 0.54 |
| Friday bonfire | 0.86 | 0.81 |
| Saturday fair | 0.43 | 0.30 |
| Saturday promenade | 0.67 | 0.56 |
| Sunday afternoon | 0.33 | 0.37 |

The sum is 2.90 against 2.76. Still pairs are fewer on the bonfire night (0.24 to 0.14) and the Saturday promenade
(0.19 to 0.09). The first reading spots stood on S-SQUARE-AUDIENCE's spots and raised Wednesday evening's still
pairs; they are now 0.8 m clear of them.

The bench (Saturday 16:00, 60 s, three runs alternated) is flat: 0.058-0.060 ms against 0.057-0.096 ms on #308.
The mannersim cost row is 694 ns against 645 ns on #308; it is red in the cloud on every branch, and a mannersim run
takes about 9 minutes on both.

## Round 3: the sea benches, winter, evenings

**What the sea benches look at** (game side, PeopleLife.cpp `RefreshSeaSights`). Once a second the game gathers what
there is to see over the water near the camera, all from lists already loaded: the birds' simulation round the camera
(`FindBirdsNear`, 90 m, the nearest twelve not perched), the sailing school's boats and launch that are out
(`ULyudSailing::GetDinghies`, `GetLaunch`, new public getters) and the motor ship on the roads
(`ULyudCruiseScenery::GetMotorShip`). Someone drawn who is outdoors, at something, still, with no manner and nothing
else to look at turns their head to the nearest sight in front of them, from 3 m out to 90 m. That lasts 3-11 s, the
curious longer, then 3-11 s of rest. The body loop does no searching: it only looks at that short list. The engine-free
sims have no birds or boats, so `watch` cannot count this; it needs a look in the engine.

**watch by date**: `run.sh watch 2027-01-20 9 9` runs that day's weather and the street's, winter's and festivals'
conditions as `run.sh soak` plays them, and fires the first snow in winter.

Winter, before the changes. On 2027-01-20 (-9 C, 09-18 h):
- The street view was 27% people on benches and 22% chatting on the pavement.
- Sun Square was 70% strolling, with stops as long as in summer.
- At -13 C on a January evening the streets were 39% strolling and 15% chatting.

Changes in the sim (Score, and the stroll stop):
- **Sitting or standing about outdoors in the frost** is penalised harder: min(1.6, (2 - T) * 0.12), up from
  min(0.8, (2 - T) * 0.06).
- **A talk on the pavement** below 2 C is penalised by min(0.9, (2 - T) * 0.07).
- **A stroll** below -2 C is penalised by min(0.7, (-2 - T) * 0.05).
- **A stroll's stop** outdoors below 0 C is shorter: x max(0.35, 1 + 0.08 T).

The cafes', clubs' and reading rooms' cold pull (WeatherPull) was already there. People are drawn indoors, not sent.

After:

| 2027-01-20, 09-18 h, -9 C | before | after |
|---|---|---|
| Sun Square person-hours | 99 | 58 |
| streets: on benches / chatting | 27% / 22% | 6% / 0% |
| standing for nothing: square, promenade, streets | 13 / 15 / 14% | 10 / 14 / 8% |

On the January evening (17-23 h, -13 C), standing for nothing is 11 / 12 / 8%. People who are out are mostly walking.

Children in the snow (snowballs, snowmen, sledges), the rink and the banya are ULyudWinterPlay's, on the game side,
and are not in these views.

**Summer evening** (2027-07-14, 20-24 h): standing for nothing is 22 / 22 / 17%. Watching the sun go down
(sun_watch, watch_sunrise, prom_sunset_bench within an hour of sunset or sunrise) is now counted as a reason in
`watch`. What remains are the stops on the evening walk after dark. The lit windows and open cafes are the city night's
(lamp kinds, chairs up, the watchman); the sim already sends people to `eat_out` until 22:30 and to `culture_evening`
and `cinema_evening`.

Spacing (`run.sh spacing`) is unchanged from #328: its scenes are warm, and the winter code does not run there.
