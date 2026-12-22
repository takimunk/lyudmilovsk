# Masha Frolova seen twice at 10:00 (unique_people test)

The Mac's `unreal/scripts/test_unique_people.sh` on main + PR #132: 40 checks, 1 failure. At 10:00, at the check
"near frolova_masha", `lyud.People.Unique` listed `TWICE frolova_masha x2`: `NpcBody_19` at UE (-21154, 37810) and
`NpcBody_39` at (-16958, 38024), 42 m apart, a `belov_misha` body beside the second. Branch `people-alive3-twin`.
Paths below are under `unreal/Lyudmilovsk/Source/Lyudmilovsk/`; line numbers are the branch's base (bf6a1e2ea) unless
said otherwise.

## What the two bodies were

**`NpcBody_19` is Masha herself**, the life's one body for her (`UPeopleLifeSubsystem::BodyFor`). (-211.54, 378.10) m is
exactly slot 1 of `S-ATON-WALK` (`town_places.json`, the Aton shoulder trail's start). After the test's clock jump to
10:00 (`lyud.Birds.Time 10 0`, `PeopleLife.cpp:866` Resettle) she picked `walk_aton` and was put at the slot; the sim
agrees: `run.sh trace frolova_masha 9 2` has her `doing walk_aton at S-ATON-WALK/trail pos -211.5 378.1` (and on the
Sunday after a 10:00 resettle, `-208.8 362.3`).

**`NpcBody_39` is not Masha: it is a townsperson in a cable car cabin wearing her model.**
- (-169.6, 380.2) m is on the sun line's span from Aton (-15, 133) to Academ (-255, 520) (`Content/Transport/network.json`,
  no `via` on that line): at Y = 380.2 the straight span is at X = -168.3, 1.3 m off, a cabin seat's offset
  (`ALyudCabin::Seat`). Nothing else is there: no place, slot, yard, hall, garden or table of any data file within 30 m.
- The only things that draw people up there are the cabins: the life's own riders (`Present`'s riding branch, the life's
  bodies, tagged `Townsfolk` if they are townsfolk, so not counted) and the stations' day's riders, whom
  `ULyudTransportSubsystem::DrawLifeRiders` (`Private/Transport/LyudTransport.cpp:1004-1029`) gives bodies of its own:
  `Model = People->ShownModel(Pid)` (the townsperson's ShownModel, else the rider's `mesh`), tagged `StationLife` only.
- Every model is one of the story's people's (`ResolveModels`: the 32 folders under `Content/Characters/Humans` are all
  someone's own body or stand-in) and the townsfolk borrow them: 19 townsfolk wear `Frolova_masha`, 30 `Belov_misha`
  (`townsfolk.json`; there is no `Characters/Humans/Town` folder, so `PeopleLife.cpp:1056` falls back to `mesh`).
- `station_life.json`: `t_yavorsky_tamar` (mesh `Frolova_masha`) rides Aton -> Zenit at 15.884 and `t_esposito_arkady`
  (mesh `Belov_misha`) Aton -> Zenit at 15.909, weekdays. The game starts Tuesday 20 October 16:00; at that hour both
  trips are not yet missed (`StationLife.cpp:185`: missed only past `At + hall minutes + 0.25 h`) and go at once
  (`:206` `N.Travel`): the two board one cabin at Aton together. The cabins run on real time (`LyudTransport.cpp` Tick:
  `Net->Step(Dt)`), not the game clock, so the test's jumps to 03:00 and 10:00 don't touch them.
- Timing: the test reaches "10:00 near frolova_masha" about 70-80 s after the world starts (10 s, the 03:00 round of a
  report and eight visits of ~5 s, the 10:00 jump's 6 s, the club and Nika). From Aton to (-169.6, 380.2) is 291 m at
  6 m/s (`network.json` `speed`) plus a 14 s dwell: ~65-75 s. The camera there is ~7 m from Masha, so the cabin 42 m
  off is within `DrawLifeRiders`' 90 m.
- So the cabin held "Masha" and "Misha" side by side: `belov_misha next to the second`. Misha's own body was not drawn
  (the lab, away), so his look was seen once and only Masha's counted twice.

## Root cause

Two rules the life keeps for its own townsfolk did not reach the features that make bodies of their own:
1. `InstanceReport` (`PeopleLife.cpp:1106`) leaves out only bodies tagged `Townsfolk`, which only `BodyFor` gives
   (`:1236`). A feature's body for a townsperson (the cabin's `StationLife`, the hall's `StationHall`, a dinghy's
   `Sailing`, a yard child, the train's conductor) in a borrowed look is counted as the look's owner: a person seen twice.
2. The life never draws a borrowed look within 60 m of its owner's shown body (`PickTownBodies`, `PeopleLife.cpp:2409`,
   "never next to the one whose own look it is"). The features don't ask: here a Masha lookalike rode by 42 m from Masha.
   That one the player sees.

Not the cause (checked): the life's own bodies (one per id, `BodyFor` only when `Bodies[Id]` is empty; named people are
never pooled: every `ReleaseBody` caller is behind `bTown`); `SetPresentedExternally` users (none takes Masha: she is no
tea host, garden neighbour, restaurant staff, crew or hall staff); PR #132's separation (an offset of at most 90 cm keyed
by person id, no body); the first-frame pose code; companies and walks in the sim (see the check below). Masha's diner
counter (`work_diner`, 14:30-22:00 on weekdays) has no body of its own (`LyudDiner.cpp` only looks for bodies).

## The fix (engine; not compiled here)

- `UPeopleLifeSubsystem::FeatureLook(Person, Model, At, NearCm)` (`PeopleLife.h`, `PeopleLife.cpp`): the look a
  feature's body shows somebody in. `Model` unless it is another person's own look and that person's body is shown
  (`GetShownBody`) within `NearCm` of `At`; then the look of another of the story's people of the same sex and age group
  (child/adult) none of whom is shown within `NearCm`, picked by a hash of the person and the model (the same each time).
  There is no unowned model to fall back on: every folder is somebody's.
- `UPeopleLifeSubsystem::MarkBorrowedLook(Body, Person, Model)`: tags `TownLook` a body showing somebody in a look
  not theirs (Person -1: nobody in the life).
- `InstanceReport`: a `TownLook` body is no sighting of the look's owner; within 60 m of the owner's shown body it is a
  `TWIN <key> lookalike <actor> (...) N m from <their actor>` line and counts in `Duplicates` (the test fails on it, as
  it should: that is what the player sees). The text now starts `N seen, N twice, N lookalikes by them;`.
- `DrawLifeRiders` (the cause): `FeatureLook(Pid, Model, seat, 90 m + 60 m)` before the model readiness check, so the
  choice is made once per body and loaded as before; `MarkBorrowedLook` after the spawn.
- `ALyudStationHall::SpawnPerson`: `FeatureLook(P.Pid, P.Model, P.At, 100 m)` (its passengers wear `halls.json`'s
  models, Masha's among them), `MarkBorrowedLook`.
- Tagged only (their model is prefetched elsewhere under its name, so not swapped): the dinghy crew
  (`LyudDinghyCrew.cpp` `SpawnBody`: `t_vinogradov_aiko` sails in Masha's look), the yard games' children, the train's
  conductor. The restaurant's waiter and cook reach the life only by reflection (`LyudRestaurantStaff`) and stay in their
  own rooms: left as they are; a `TWIN` line there would say so.

What this doesn't do: a feature body made with a borrowed look keeps it; if the owner later walks within 60 m of it (a
hall passenger, the cabin passing over) it is a `TWIN` line. The life re-picks its own four times a second; the
features can't without a pop.

## The life's side: `tools/peoplesim/run.sh unique [days]`

`tools/peoplesim/unique_people.h`: all 990 people from Tuesday 16:00 (a new game), the clock set back to 03:00, then on
to 10:00 (as the test), then 7 days at 1 s steps (a time-scaled afternoon of 4 s steps, a 3 h jump on day 3), looked at
every 5 s (~120 000 looks). Every look checks, for everybody:
- slots: nobody twice among a slot's users; a slot lists only those whose one `Reserved` slot it is; whoever holds a slot
  is listed there; whoever is at a slot (doing, settling, leaving) holds it (except a gathering's joiners, a follower
  level with the leader and a chat going on by its middle's slot: not held by design, `JoinHuddle`, `Accompany`; and one
  let go of by a leader with nowhere of their own, up that very step);
- company: a follower's leader is somebody else who follows nobody and names them among its mates; nobody follows and
  leads at once; a leader's mates follow them or were asked along; `Walkers` is exactly the followers, each once; a
  tethered follower is within 80 m (where `Accompany` lets go);
- two talking talk to each other (outside gatherings, where the joiner talks to the middle one way by design); two
  stopped on the way stand with each other; a gathering's middle is its own middle; two skating together skate together.

First run (before the fix below): every company and pairing rule held. One real inconsistency: **Resettle cleared every
slot's users but left each person's `Reserved`** (`PeopleSim.cpp` `FWorld::Resettle`). The townsfolk waiting in
`SettleQueue` (placed 120 a step after a jump or a load) held a slot that didn't list them for those steps (2857 looks
in the first day). Harmless for bodies (no stand spot is read off a person not in the users), but a stale hold; fixed:
Resettle lets go of `Reserved` and `StandI` with the users. After it, all 14 rules hold over the week (see the commit
message for the run).

The sim has one `Pos` per person, so it can't put a person in two places itself; these rules cover the states that would
let two things each claim one person. `bExternal` (drawn by a feature) is set only by the game, so that one is the
engine's: `lyud.People.Unique`.

## What the Mac must run

1. Build (watch `-Wshadow`: the new locals are `LookOwner`, `NumPeople`, `ShownNear`, `Like`, `Looks`, `Other`, `Hash`,
   `Twins`, `Twice`, `Flagged`, `LookLife`; `HashCombineFast` and `TArray<FString>::Sort` as used elsewhere).
2. `unreal/scripts/test_unique_people.sh`: expect `result PASS`. At "10:00 near frolova_masha" the report should list no
   `TWICE`; if the Aton cabin is in range there may be lookalikes (`N lookalikes by them` > 0 only with `TWIN` lines,
   which fail). The `UNIQUETEST` lines from 16:00 on show `Transport: station life: ...` and the rides in the log.
3. By hand: a new game (Tuesday 16:00), stand on the Aton shoulder trail at (-211, 378) m (`Dev.Tp` or `lyud.People.Order
   frolova_masha walk_aton S-ATON-WALK` and go to her), wait ~70 s for the first cabin from Aton and run
   `lyud.People.Unique`: no `TWICE frolova_masha`; the cabin's rider who wore Masha's look (`t_yavorsky_tamar`) wears
   another woman's (Misha's lookalike stays: Misha himself is at the lab).
4. `lyud.People.Unique` at Academ's hall in the morning rush (07:30-09:00, Masha at the diner from 14:30 on weekdays, so
   try 15:00 at the Academ hall too): no `TWIN`.
