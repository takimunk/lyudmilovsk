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
