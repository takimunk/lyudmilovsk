# People spacing: soft appearing and vanishing of townsfolk (body pick in view)

Finding 3 of `engine.md`: with more than `lyud.People.TownBodies` (48) townsfolk within the draw distance (the weekend
fair, the promenade dances, a festival), the nearest-48 order changed four times a second and people **vanished and
appeared a few metres from the camera**. Branch `people-spacing2-fade` (from `people-spacing`). Not compiled here: the
Mac thread builds it. Paths are under `unreal/Lyudmilovsk/Source/Lyudmilovsk/`.

## What changed

All in `Private/People/PeopleLife.cpp` / `Public/People/PeopleLife.h` (`UPeopleLifeSubsystem::PickTownBodies`,
`Present`, `ReleaseBody`, new `LogTownPops`; `ANpcBody::BeginFade/StepFade/EndFade/ApplyFade`). `PeopleSim`,
`LyudBodyAnim`, the station hall and the meshes are untouched.

The pick still runs every 0.25 s over the town's people (the same one loop as before, no new full-pool loop, no traces,
no allocations after the first pick: `TownNear` keeps its capacity, the new per-person arrays are sized once to the
town's people). What it now does, under `lyud.People.PopPick 1` (default):

1. **In view** per candidate: in the view's cone (half the field of view + 15 deg, a 60 cm margin for the body, anyone
   within 2.5 m counts) by one dot product. For somebody who already has a body it must also have been **on screen in
   the last 0.3 s** (`GetLastRenderTimeOnScreen`, the engine's own frustum and occlusion culling: behind a wall, a stall
   or a crowd's backs counts as out of sight, at no cost).
2. **Score** (smaller first): distance; drawn and in view x0.5, drawn out of view x0.75 (the old keep bonus); a new one
   who is near (`lyud.People.PopNear`, 40 m), in view at this pick *and* the last one, and not just out of a door
   ("stare") gets +PopNear, so out-of-sight people take the free bodies first.
3. **Choice**: first everybody drawn and in view keeps their body, up to `TownBodies + lyud.People.TownBodiesSlack`
   (6) (so nobody vanishes in front of the camera because somebody behind it came nearer); then the rest by score up to
   `TownBodies`; a "stare" newcomer only while the budget allows (`lyud.People.SwapsInView`, 1 a second, 2 saved up at
   most), else held back for a later pick (when they or the camera move, they come in out of sight, at the view's
   edge, or farther off).
4. **Doors**: someone who was inside a building shell, drawn by a feature (`bExternal`), hidden or away counts as
   coming out of a door for the next 3 picks (0.75 s): appears at once, no budget (a door, a hand-back from the yard
   game's or the tea's body, a train's arrival).
5. **Pan edge**: somebody not in the view at the last pick but in it now (the camera turned, they came round the view's
   edge) appears at once: the cone is wider than the frame, so this is at or just outside the frame's edge. Turning on
   the spot fills the new view at the normal speed; only those in plain sight for two picks are held back.

`lyud.People.PopPick 0` is the old pick exactly (nearest `TownBodies`, x0.75 keep, no slack, no budget): the "before".

Untouched on purpose: the first-frame pose fix (`bPoseStale` in `ANpcBody::Drive`; a body handed out still poses at once),
the named / `TalkAs` people (`ReleaseBody` keeps their body), the twin-look rule (a borrowed look never within 60 m of
its owner: still hidden at once, now counted), cable car riders and fair ride seats (`Present` still marks a shown rider
allowed; `SeatCarriers` read `TownAllowed` as before), the prefetch (`BodyFor` / `ULyudPrefetch` unchanged; a body not
ready yet just shows a frame or two later), the separation (`SepPrev/SepNow/SepOffset` untouched; a body that appears
is still put out of the others at once).

Cost: the same pick loop plus a dot product, one float read from the mesh for drawn candidates, two short passes over
`TownNear` (a few hundred entries) 4x a second. Frame cost is flat: up to 6 more bodies drawn only while that many
drawn people stay in sight over the cap (the log's "drawn max" and "over the cap" say how often).

## Dithered fade (behind `lyud.People.FadeBodies`, default 0 = off)

When a swap near in sight cannot be avoided (budget spent on a stare newcomer, or more people in sight than cap + slack),
`lyud.People.FadeBodies <seconds>` (try 0.35) makes it a dither instead of a pop:

- a body given near in sight starts at `BodyFade` 0 and steps to 1 over that time in `Present`;
- one let go of near in sight stays allowed (a moment over the cap) and steps to 0, and is handed back to the pool at
  the first pick after it reaches 0 (`ReleaseBody` puts it back to 1 for its next wearer).

`ANpcBody::ApplyFade` calls `Mesh->SetScalarParameterValueOnMaterials("BodyFade", v)` only on a 1/32 step or at the
ends (a dozen sets for a 0.35 s fade, none for a body at 1). `UMeshComponent` keeps a parameter cache and makes a dynamic
instance only of materials that **have** the parameter, once per body; no `MarkRenderStateDirty` per frame (the one
`SetMaterial` when an instance is first made is inside the engine call). Props in the hands are not faded.

**The materials do not have it yet** (checked `unreal/scripts/import_humans.py`: `M_HumanSkin/Cloth` opaque,
`M_HumanHair/Eye` masked; `unreal/scripts/import_residents.py`: `M_Resident_Opaque` opaque + subsurface,
`M_Resident_Masked` masked; none has a dither or a fade parameter). So with the cvar on today nothing changes on screen
and no dynamic instances are made. For the fade to show, a mesh/material thread must give the townsfolk's masters
(`M_Resident_Opaque`, `M_Resident_Masked`; `M_Human*` if the cast is also pooled):

- a scalar parameter **`BodyFade`**, default **1**;
- **Opacity Mask** = `DitherTemporalAA(Alpha Threshold = BodyFade)` (masked masters: multiply it with their mask), blend
  mode **Masked** (the opaque master becomes masked: costs early-Z/depth prepass work on every resident pixel, so better
  a static switch `UseBodyFade` default off with only a pooled-townsfolk variant on, or measure on the Mac first);
- the same mask in the shadow pass comes for free (masked materials cast dithered shadows).
Never translucency.

## Measuring (lyud.People.PopStats)

`lyud.People.PopStats 1` logs once a minute (and once more when set back to 0):

```
PEOPLEPOP 60 s: in sight near 0.0/min appeared, 0.0/min vanished, 0.0/min faded out; 3.0/min at the view's edge;
swaps 40.0/min, held back 12, twins hidden 0; drawn max 52 (over the cap in 30 of 240 picks), candidates max 140; pick view, cap 48
```

- **appeared**: a new body near (PopNear) in plain sight two picks running, not from a door: the pops the owner sees.
- **vanished**: a drawn body near and on screen let go of (not faded): the other half of the pops.
- **faded out**: the same, but dithered (FadeBodies on).
- **at the view's edge**: appeared near and in the cone, but not in it at the last pick (the pan edge; should be unseen).
- **swaps**: every body given or taken; **held back**: stare newcomers deferred by the budget; **twins hidden**: drawn
  people hidden because their look's owner came within 60 m (unchanged rule, a pop source of its own).
- **drawn max / over the cap**: how far the slack and fade-outs went over `TownBodies`.

`lyud.People.PopStats 2` also logs every pop in sight (`PEOPLEPOP in|out person N at D m in sight`): `lyud.People.Who N`
says who.

## Mac checks

Build first; watch for: `GetLastRenderTimeOnScreen()` on `USkeletalMeshComponent` (a `UPrimitiveComponent` const
method, float), `SetScalarParameterValueOnMaterials` (`UMeshComponent`), `PlayerCameraManager->GetFOVAngle()` on a
const `APlayerController*`, the nested `FTownPick` struct and `static constexpr uint8 TownPick*` constants inside the
`UCLASS` (no UPROPERTY on them), `TownNear` now `TArray<FTownPick>` (only `PeopleLife.cpp` used it).

Then, each test **one minute standing still and one minute turning slowly**, same spot, `stat unit` open:

1. **Weekend fair, evening.** `Dev.Do wfair.evening` (forces the fair open and lit at any hour; 20:30 is its own time),
   `Dev.Tp wfair.lane`, camera along the lane into the crowd.
   - before: `lyud.People.PopPick 0`, `lyud.People.PopStats 1`, wait for the line, `lyud.People.PopStats 0`;
   - after: `lyud.People.PopPick 1`, `lyud.People.PopStats 1`, same.
   Expect "appeared" + "vanished" near zero with PopPick 1 (from several a minute), "held back" > 0, drawn max ≤ 54.
2. **Promenade dances, 20:30.** `Dev.Do street.prom_dances`, `Dev.Tp promenade.evening`; same before/after pair.
3. **Budget and slack.** `lyud.People.SwapsInView 0` (no pops in sight at all: the crowd in front fills only as people
   move or the camera turns; is it too sparse?) and `3` (looser). `lyud.People.TownBodiesSlack 0` vs `6` vs `12`:
   "vanished" against `stat unit` (each extra body is a skinned mesh: GPU/RT cost of ~1/48 of the crowd's).
4. **Turning round.** In the fair, turn 180 deg in a second: the new view should fill at once (they count as pan edge,
   "at the view's edge" rises, "appeared" does not).
5. **Doors.** `Dev.Tp promenade.evening` at shop closing (19:00-20:00): people coming out of shops appear at the door
   (counted neither as appeared nor held back).
6. **Fade path (only once a material has `BodyFade`).** `lyud.People.FadeBodies 0.35`, test 1 again: pops become
   "faded out"; look for a stuck half-dithered body (should never happen: `ReleaseBody` and `FadeBodies 0` restore 1),
   and `stat unit` for the masked material's cost.
7. **Regressions.** The first-frame pose (no T-pose on appear, `lyud.People.TownBodies 8` stress), the cable car
   platforms and fair ride seats (riders still drawn), `lyud.People.Overlaps` unchanged, `lyud.People.Unique` at a
   station (nobody drawn twice).

Report the before/after PEOPLEPOP lines from 1 and 2, and drawn max with `stat unit` from 3.
