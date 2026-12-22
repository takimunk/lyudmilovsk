# People alive: manners, gestures, looks (audit, 2026-12-22)

What somebody who stops and watches sees a resident *do with their body* while at something: the manners
(`Private/People/PeopleManners.{h,cpp}`, `Content/PeopleData/manners.json`), the gestures that draw them
(`BodyGestures.{h,cpp}`), the looks at the player and at each other (`FManners::Notice`, `FManners::Passing`), and the
lines said for them (town talk). Not the day's rhythm (where people go and when: PeopleSim/PeopleDays/PeoplePursuits).

## How it was measured

`tools/mannersim/run.sh alive` (new: `tools/mannersim/alive.h`, ~3.5 min). Two days of the whole town, a second a step,
everybody the game could draw updated as the game does (`Update` each step, `Passing` every 2 s; the game: every
frame and twice a second):

- **a Wednesday with a shower 14:00-15:00, and a Saturday** (dry, mild).
- **repeats**: each pick (a manner chosen from manners.json, not forced, not a reaction) against the same person's last
  pick; and for the *generic* rows (a fidget anybody may do anywhere: no `doing`, `at`, `chore`, `gather`, `going`,
  `after`, `has`, `lead`, `waiting`, sky show; `FMannerDef::bGeneric`) whether somebody within 8 m is doing the same
  one at that moment.
- **synchrony**: a *view* is a 16 m square with 6+ people out of doors (8+ for the check). Every start (picks, forced
  rows, reactions; not the sky show's rows: a firework turns heads together) goes into the second it begins in (a
  reaction can be asked for a beat ahead). Worst = the most of one view starting the same gesture in the same second;
  a *chorus* = 3+ of one view in one second.
- **persona**: picks an hour and the mean idle gap (end of a manner to the next pick) by nerve tercile (<0.38, <0.6,
  above); look length at the player by curiosity tercile; greetings an hour by warmth tercile.
- **reactions**: the rain's start (who of those out of doors takes up the weather's row when: umbrella, an arm over the
  head, arms round themselves) and end (umbrellas put away); the low sun (out of doors, standing: shade_eyes, look_sky,
  photo; against noon); friends and neighbours passing (a greeting answered within 2 s by somebody within 5.5 m; both
  looking at each other); **the player**: every 10 minutes 08:00-21:00 a scene at the busiest spot out of doors (the
  awake person with most awake people within 6 m), in turn: he walks up from 16 m at 1.3 m/s and stands 0.9 m in front
  of them (`hero_close`); runs past 1.5 m in front at 5 m/s; creeps up from 8 m behind, crouched, at 1 m/s. `Notice`
  four times a second, as the game. For the group (awake within 6 m of the one he comes to): who could see him (within
  6 m, in front), who looked, when, how long; whether half the group (3 or more) turned to him in the same second.

The base was measured with the same `alive.h` on `origin/people-spacing2` (09b1ddb1d, one field added to the header so
it builds). Both days are the house seed (`SIM_SEED` moves them).

## Findings (before)

| | before | after |
|---|---|---|
| a fidget twice running (generic picks, both days) | **7.9%** (fold_arms 33k of 54k repeats) | 2.1% |
| the same fidget a neighbour within 8 m is doing | 9.4% | 4.4% |
| worst share of one view (8+) starting one gesture (not a greeting) in one second | **100%** (10 of 10 cover_head, Wed 14:46) | 25% |
| choruses (3+ of a view in one second, any gesture) | 113 in 557k view-seconds (nod 67, fold_arms 26, cover_head 5, umbrella 4) | 2 (shade_eyes) |
| the rain begins: of 344 out of doors, took it up in the first second | **88%** (90% by 1 s) | 8% (half by 3 s, 90% by 5 s) |
| the rain stops: umbrellas put away in the first second | **20 of 20** | 0 of 20 |
| the player walks up: half the group (3+) turns in the same second | 22% of 46 scenes (Wed 40%) | 4% |
| ... of those who could see him, looked | **92%** (311 of 338), mean 1.3 s after | 62% (208), 5-6 s after on average |
| the curious look longer | 5.5 s against 2.7 | 5.4 s against 2.8 (kept) |
| stands in their face (`hero_close` said): the nervous step back / close up | **0 of 13** (calm 0 of 13) | 13 of 13 (calm 0 of 13; 6 of them nod) |
| creeps up behind: a start (the jumpy) | 2 in 48 scenes | 12 |
| idle gap, calm against nervous (Wed) | 82.8 s against 75.3 (the same tempo) | 96.9 s against 73.5 |
| picks an hour drawn, low / high nerve (Wed) | 34 / 41 | 32 / 45 |
| greetings that are half an exchange (answered) | **27%** (5.5k of 40k); both turned to each other 1.1k | 74% (14.8k of 39.9k); both turned 14.4k |
| the low sun: those out standing who look up or shade their eyes (Wed) | 5.6% (noon 2.4%) | 6.6% (noon 2.7%) |
| an update (ns, one run alone on this machine, Wed / Sat) | 459 / 540 | 525 / 507 |

What a watcher would have seen, and why:

1. **Fold arms, fold arms, fold arms.** A standing person's generic choice is a handful of rows (fold_arms 1.0,
   hands_hips 0.5, look_sky 0.4, check_watch 0.3, scratch_head 0.25), and fold_arms' cooldown (40 s) is shorter than a
   typical idle stretch (5-14 s a pick, the idle weight ~3 picked again and again), so the same one came back with only
   idling between: 7.9% of generic picks overall, but for whoever stands somewhere a while it is most of what they do.
   Nothing remembered what they did before last.
2. **Everybody to the rain in the same second.** The weather rows are `force`: the once-a-second check takes them up
   the first second they fit, and `Rain > 0.2` is crossed by the whole street in one frame. 88% of those out of doors
   opened the umbrella / threw an arm over the head within the first second; at the end all umbrellas closed together.
   The worst view: 10 of 10 people throwing an arm over the head in one second (a group coming out into the rain).
3. **Nods in chorus.** `Passing` handles everybody in one call: a few people walking past a group of neighbours each
   greeted somebody in that same call and each answer came 0.35-0.85 s later, so 3-4 of a view nodded in one second
   (67 of the 113 choruses). A household walking along together greeted *each other* every 90 s (`bKnow` is true for
   one's own household; only the talk partner was left out).
4. **Greetings unanswered, heads not turned.** Only 27% of greetings were answered: the one greeted answers only if
   their look is free (`LookAt == -2`), and a passing glance at anybody else blocked it; the greeter didn't look at
   whom they greeted (only over the shoulder), so "both turn" was 366 of 13.6k.
5. **The whole group turns to the player at once.** The glance was a 0.25-0.6 chance every quarter second while he is
   in range, so practically everybody in range looked within a second of him coming into it (92% of those who could see
   him; on the Wednesday half the group turned in the same second in 40% of the scenes). Distance and temperament made
   no difference to *when*.
6. **Nobody minds the player in their face.** `hero_close` gave a line (town talk) and a look, the same for everybody;
   the nervous didn't step back, the reserved didn't close up, nobody started when crept up on.
7. **One tempo for all.** How long a fidget is held and how long one idles between were the same dice for everybody; the
   persona only shifted *which* (a few rows have a `trait`) and the idle weight (calm idle a bit more often). Calm and
   nervous kept nearly the same rhythm (82.8 against 75.3 s).
8. **The low sun** already turned some heads (shade_eyes at sunset for a list of activities, photo on the promenade) but
   nobody standing about elsewhere did.

## Fixes (model only, existing manners and clips)

All in `PeopleManners.cpp` (+ fields in the header), no allocation after Bind, per person per frame still O(1):

- **No-repeat ring** (`FMannerState::Ring`, the last three generic picks): the latest ×0.08, the two before ×0.4.
  Rows tied to what they do (dominoes slapped down, the spade, a sail clip) are not generic and repeat as they should.
- **Not copied from a neighbour**: every start leaves a mark (manner, time) in a fixed 1024×4 hash grid of 8 m cells
  (`FManners::Marks`, 32 KB, `Mark`/`MarkedNear`: 9 cells × 4 slots). A generic row begun in the 3×3 cells round them
  in the last 12 s is ×0.2 (×0.05 if in the last 2 s).
- **As busy as before, only varied**: what the ring and the marks take from the generic rows goes back to the other
  generic rows of that pick (×up to 2.5), not to standing idle, so the share of time with a manner is unchanged (the
  fair's cashier stays at 42% busy; the default suite's "busy with the hands at least 40%" fell to 34% without it).
- **Persona tempo**: a generic fidget is held ×(1.25 - 0.5 nerve); the idle stretch in their own time is (4..13 s)
  ×(1.45 - 0.9 nerve); at work (a non-free activity) it stays 5..14 s: the work sets the pace.
  `"trait": "-warmth"` (new: the less of it, the likelier) on the generic fold_arms: the reserved fold their arms.
- **The weather each at their own beat**: a weather row (`force` + `rain: 1`) that fits is taken up at
  `MustAt` = 0.3 + up to 1.5..5.5 s (sooner for the prepared and the jumpy: tidy, nerve); put off 0.4-1.3 s (3 times at
  most) if two round them took it up that very second. Put away 0.6 + up to 1.5..4.5 s after it stops fitting (sooner for
  the jumpy). Going in at a door or a change of pose still ends it at once (no umbrella indoors). Where it is wet enough
  to mind is a little different for each (`Rain > 0.12..0.28` by their id), so a shower coming on in the game (the
  weather ramps) is felt over its first seconds. Other forced rows (the rod, the book, the mop) start at once, as before.
- **The player looked at as people do**: whether to look is decided once when he comes into sight (0.3 + 0.5 curiosity,
  +0.35 for a run, a child, a lamp in the dark; ×0.35 over a book or a phone; ÷(1 + 0.3 × how many already look at
  him)), and *when* is a beat (0.25 + 0.06 s a metre + up to 1-3 s, longer for the incurious, +0.8 s over a book; ×0.6
  if he runs: footsteps are heard). Who decided not to isn't asked again for 6-14 s. `FManners::HeroLooks` (8 floats)
  holds the current lookers.
- **`hero_close` reactions**: the nervous (nerve > 0.6) step back (`FMannerState::BackOffUntil`, 1.2-1.8 s: see the
  engine below) and fold their arms or hug themselves; the reserved and edgy fold their arms; the warm and easy nod; the
  curious keep looking 2-6 s. Each a beat (0.2-0.7 s) after the moment.
- **`hero_sneaks`**: the jumpy (nerve > 0.55) start: a hug_self of 1.2-2 s, besides turning round.
- **Greetings**: nobody greets the company they walk with (`WalkWith` either way, the same leader, or one's household
  walking within 3.5 m); the reserved let a *neighbour* go by unnodded now and then (0.45 + 0.6 warmth; a friend is
  always greeted); the greeter looks at whom they greet; the one greeted answers even if they were glancing at somebody
  else (not if they look at the player); a greeting after others round them in the last 2 s comes 0.5-1.4 s after each
  (3 at most), and so does the answer (counted without its own greeting); the answer is 0.35-0.85 s plus up to 0.4 s more
  for the reserved.
- **The low sun**: a generic `shade_eyes` row for anybody standing out of doors while the sun is low and not clouded
  (curiosity; not jogging, playing, fishing, painting; cooldown 240 s).
- **Idle fidgets** (`LyudGesture::PickFidget`, BodyGestures): an optional `Avoid` (the last fidget) ×0.15. The default
  keeps the old behaviour until the anim instance passes it (engine, below).

## The checks (`run.sh alive`, failing on the old behaviour)

| check | before | after |
|---|---|---|
| a fidget isn't done twice running (< 12%) | ok 7.9% | ok 2.1% |
| ... nor the one a neighbour within 8 m is doing (< 20%) | ok 9.4% | ok 4.4% |
| **in one view (8+) no more than a third start the same gesture (not a greeting) in the same second** | **FAIL 100%** | ok 25% |
| **3+ of a view in one second (any, greetings too): fewer than 1 in 20,000 view-seconds** | **FAIL 113 in 557k** | ok 2 |
| **the rain: < 1/3 in the first second, 90% between 2 and 12 s** | **FAIL 302 of 344, 1 s** | ok 28 of 344, 5 s |
| **the rain's end: < 1/3 of umbrellas put away in the first second** | **FAIL 20 of 20** | ok 0 of 20 |
| **the player walks up: half the group (3+) in the same second in < 15% of scenes** | **FAIL 22%** | ok 4% |
| **... 40-90% of those who could see him look** | **FAIL 92%** | ok 62% |
| the curious look longer (×1.3) | ok | ok |
| **`hero_close` said: over half the nervous step back or close up, at most a quarter of the calm** | **FAIL 0 of 13** | ok 13 of 13, calm 0 of 13 |
| **the calm idle ×1.25 longer than the nervous (their own time; at work the work sets it)** | **FAIL 82.8 / 75.3** | ok 96.9 / 73.5 |
| **a greeting in passing is answered (half of greetings are in an exchange)** | **FAIL 27%** | ok 74% |
| the low sun turns heads (×2 noon) | ok | ok |

Robustness: `SIM_SEED=1` and `2` pass all of them too. The synchrony bars are maxima over two days and the scene bars
counts over ~46 scenes, so a content change can move them a few points; the 8+ worst leaves out greetings (a greeting
and its answer come as a pair; the chorus bar still counts them). Measure a couple of seeds before moving a bar. The sim
skips the first two minutes for synchrony (everybody's state is set at once as the world begins: the anglers all take up
the rod on the first update).

## For the engine side (not changed here: PeopleLife.cpp, LyudBodyAnim)

1. **Step back** (`FMannerState::BackOffUntil`): when `MNow.Clock < St.BackOffUntil` and the person stands (`Stand`,
   `Look`, `Talk`; not seated, not at a counter), `UPeopleLifeSubsystem`'s drive (next to `St.LookAt`/`St.bTurn`,
   PeopleLife.cpp ~1761) should ease the body ~0.35-0.45 m away from the player (along `At - PawnFeet`, flattened) over
   the window and keep it there till the person's own placement moves them on (a spring on the drawn offset, not the
   sim's position, so the life isn't disturbed; zero it when the activity changes). Without it the nervous only fold their
   arms / hug themselves, which already reads, but the step is the strongest tell.
2. **Reactions that start a beat ahead**: `React(..., Clock + Beat, ...)` (answers, `hero_close`, `hero_sneaks`,
   greetings after others) leaves `St.Start` up to ~4 s in the future, so `SetManner`'s `Since` is negative for that
   while. `LyudGesture::Eval` is envelope-gated (`SmoothStep(0, In, T)` = 0 for T < 0) for every reaction manner (wave,
   nod, fold_arms, hug_self), so nothing shows until it starts; the hand drops from the previous manner meanwhile. If a
   `ClipFor` clip is ever given to one of these, its start time must be clamped at 0 (`FMath::Max(0.f, Since)`).
3. **Idle fidgets**: `ULyudBodyAnimInstance` (LyudBodyAnim.cpp ~1537) should keep the last fidget (`uint8
   FidgetLastKind`, set when a fidget ends) and call `PickFidget(FidgetTraits, bFidgetSeatedClip, FidgetRoll(4u),
   (EFidget)FidgetLastKind)`. Today the same weight-shift can come twice running (stateless pick, ~30% of a standing
   adult's weights).
4. **Lamps coming on**: there is no "the street lamps just came on" in `FMannerNow`. A `float LampsOnAt` (game seconds,
   from the lighting subsystem) would let a few out of doors glance up at the nearest lamp for a second (a look target,
   not a manner), staggered as the weather rows are. Not added: nothing in the model could test it without the lamps'
   places.
5. **Applause**: `clap` at a gathering (`gather: watch`) is picked at random times by each; at a real concert the
   applause comes at a song's end, together but not on the same frame. The festival subsystem could raise a short
   "applause" window (`FMannerNow::Applause`) and the picks then go to clap with the weather rows' kind of beat. Content,
   not done here.
6. **Cadence**: the sim steps a second, the game a frame. `Update`'s `CheckAt` (0.8-1.2 s) and `Notice` every 0.25 s are
   unchanged, so the game's spread is the sim's or wider. `Passing` runs twice a second in the game (every 2 s in the
   sim): the greeting lags are in seconds, not calls, so they hold.

## Not touched

- What people say (town talk, `tools/barks`): the barks already keep a ring of recent lines (`FBook::IsRecent`); the
  events that ask for lines (`hero_close`, `hero_runs`) are as frequent as before (the events' conditions and cooldowns
  are unchanged), and now the looks and reactions around them are staggered, so a group doesn't turn and speak as one.
- Running past: half the group (3+) still turns within a second in 33 of 45 scenes (before 39): his footsteps are heard
  by all at once; left as it is.
- The rhythm of the day (who is where): the other audit.
