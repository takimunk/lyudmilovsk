# scenes2: findings (round 2: gestures/manners review, station hall props, band and kvass seller, sky-show direction)

Owned: Private/People/BodyGestures.{h,cpp}, Private/People/PeopleManners.{h,cpp}, Content/PeopleData/manners.json,
tools/mannersim/*, tools/ship/cruise_people.py, Private/Transport/LyudStationHall.cpp + Public/Transport/LyudStationHall.h.
Paths are under unreal/Lyudmilovsk/Source/Lyudmilovsk unless they start with tools/ or Content/. I couldn't compile anything
here because there is no Unreal. PeopleManners + mannersim were built with clang (-Wall -Wshadow) and run (see the end).
tools/check_unity_names.py reports 0 duplicates and 0 shadowed names.

## Round-1 diff review (fefafe47: BodyGestures.cpp, PeopleManners.cpp, manners.json)

No compile errors found. Passing's new locals (DefB, bBusyB, OffB, bCanTurnB, Beat) shadow no member or outer local.
DefOf, OffFacing, FMannerState::bTurn and Rand(SB.Rng) all exist with those signatures. The BodyGestures edits are numbers
plus one new local (Grip) in a case block.

Logic checked and found fine:
- React(B, ..., Now.Clock + Beat) starts the answer in the future, so Since = Clock - Start < 0. Every Wave and Nod
  weight goes through Envelope, and FMath::SmoothStep(0, In, T < 0) = 0, so nothing shows before the beat. B's previous
  manner ends at once (End with the future clock), which only pushes that manner's cooldown on by < 1 s.
- Moving the work rows above the rain rows leaves RowOf (each manner's first row) the same for every manner. Re-checked
  after this round's insertions: torch, carry_bag and mop still resolve to the town rows.

## FIXED

### MED - Transport/LyudStationHall.cpp SpawnPerson (~535): hall readers and eaters hold nothing
- Seen: in a station hall, people with EHallPose::Read / Eat play the Read and Eat clips with both hands shaped round
  nothing (callers.md).
- Fix: as round 1 did for cable-car readers. SM_Prop_book and /Game/Food/Meshes/SM_Spoon are looked up once per hall
  (FindObject, then LoadObject quiet, guarded by bPosePropsLooked). They are cached in `UPROPERTY(Transient) HallBook /
  HallSpoon` (LyudStationHall.h), and `B->SetPoseProps(HallBook, HallSpoon)` is called right after Setup. ANpcBody::Drive
  shows them only while the real A_Human_Read / A_Human_Eat clip plays. Nothing is loaded per frame.

### MED - manners.json + new manner KeepTime: the promenade's brass band stands idle or folds its arms while "playing"
- Seen: on a summer Sunday, 15-17, the band's eight (band_play) stand in the stand idle, with FoldArms variants.
- No instrument prop exists. Checked blender/humans/props.py and Content/Characters/Humans/Props: no SM_Prop_ is a
  trumpet, tuba, accordion, drum or anything like one. So no instrument hold was made: hands round an invisible trumpet
  read worse than idle.
- Fix: a new manner `keep_time` (EManner::KeepTime, appended after SailCheer, so existing numbers stay):
  - the beat at ~100 a minute;
  - the back and head sway on every other beat, and the head nods on each;
  - the main hand pats the side of the thigh (seated: the top of the thigh), the other hangs easy (weight 0.6);
  - every ~13 s it rests for ~2.5 s;
  - a per-person phase.
  Both arms get goals, so the FoldArms clip variant is covered.
- Rows for band_play (stand): keep_time (weight 8, 20-60 s), sway (2), hands_back (1, "between pieces").
  phone_call and phone_scroll now exclude band_play. The ship's band (band_concert*, sit) also gets keep_time through
  tools/ship/cruise_people.py's MANNER_ROWS.
- KeepTime and Serve count as "busy" in Passing (`>= SailRig`), so a musician or vendor at work doesn't wave back.
- ClipFor's sail range is now `SailRig..SailCheer` (the static_assert was `Num - SailRig` and would have failed).

### MED - manners.json + new manner Serve: the kvass seller (vend_kvass) has no manner
- Fix: a new manner `serve` (EManner::Serve, prop cup, which exists as SM_Prop_cup). It runs an 11 s cycle:
  - the mug held at the chest;
  - lowered ahead to a little over the counter's height, with the other hand up on the tap above it and the head down at
    the filling (~2.6 s);
  - handed out over the counter at arm's length (~1.4 s);
  - back to the chest.
  The cup grip is curl 0.6, as round 1 set for the 7 cm cup.
- Row: vend_kvass (stand), weight 6, 11-33 s, cooldown 8. The generic hands_hips and fold_arms rows still fill the gaps.

### LOW - tools/ship/cruise_people.py: the bosun's torch and boarding suitcases lose to the umbrella in the rain
- Fix: the three forced tool rows moved to MANNER_ROWS_FIRST. manners_text() inserts them just before the rain's first
  row (umbrella), as the town's work rows are. manners.json was regenerated with the tool's own manners_text(), so the
  file and the tool agree.

### MED - BodyGestures (LookSky, PointSky, Photo): sky shows have a strength but no direction (the gesture half)
- FBody gets `bool bSkyDir` and `float SkyYaw`: the show's bearing from the body's facing, in degrees, + to the right, as
  an actor's yaw grows.
- With bSkyDir set:
  - LookSky: the head turns to the show (clamped to +-60), and its wander shrinks to +-6.
  - PointSky: the hand on the show's side points (the main hand unless the show is >25 degrees to the other side). Its
    goal is turned round the head to the bearing (-20..80 degrees off that arm's straight ahead), and the head follows
    (+-60).
  - Photo: the head (and the camera anchored on it) goes up 16 and round to the show.
- Without bSkyDir every gesture is exactly as before.
- The plumbing is in PeopleLife.cpp (life2's file). See below; until that lands nothing changes in game.

### mannersim (tools/mannersim/mannersim.cpp)
- A sixth day: "a hot Sunday, the band on the promenade" (Sunday, 26 C, conditions street_hot + prom_band). FDay gained
  `Conditions`, which are switched on through FWorld::SetCondition.
- A new check: on that day the band keeps time and the kvass seller pours.
- "every manner is seen" counts that day too. Without it, keep_time and serve were never seen, because no other day has
  the band or the barrel.

## NOT FIXED (other owners)

### MED - PeopleLife.cpp (life2): the sky show's direction, to feed BodyGestures' FBody::bSkyDir/SkyYaw
Suggested code. Names are suggestions; check them against the current file:
```cpp
// PeopleLife.h, UPeopleLifeSubsystem:
void SetSkyShow(FName What, float Strength = 1.f, float Seconds = 8.f, const FVector& At = FVector::ZeroVector);
FVector TimedShowAt = FVector::ZeroVector;     // where the timed show goes up (the fireworks' launch); zero: nowhere in particular
FVector SkyShowAt = FVector::ZeroVector;       // RefreshSkyShow: the show's place (fireworks) ...
FVector SkyShowDir = FVector::ZeroVector;      // ... or its horizontal direction (aurora: north; rainbow: away from the sun); both zero: none
// ANpcBody (public):
void SetMannerSky(bool bOn, float WorldYaw) { bMannerSky = bOn; MannerSkyYaw = WorldYaw; }
bool bMannerSky = false; float MannerSkyYaw = 0.f;   // (private members)

// SetSkyShow: TimedShowAt = At;
// RefreshSkyShow, where What is decided (ALyudSky* Sky found once and cached like RareSky):
//   aurora:  SkyShowDir = Sky ? Sky->BearingDirection(0.0).GetSafeNormal2D() : FVector::ZeroVector;  SkyShowAt = Zero
//   rainbow: SkyShowDir = Sky ? (-Sky->SunDirection()).GetSafeNormal2D() : Zero;                     SkyShowAt = Zero
//   the timed branch: SkyShowAt = TimedShowAt; SkyShowDir = Zero   (meteors: both zero: anywhere)
// In the present loop, right after Body->SetManner(...):
const bool bSkyRow = Def && Def->bSkyShow && (!SkyShowAt.IsZero() || !SkyShowDir.IsZero());
float ShowYaw = 0.f;
if (bSkyRow)
{
	const FVector D = !SkyShowAt.IsZero() ? (SkyShowAt - At).GetSafeNormal2D() : SkyShowDir;
	ShowYaw = (float)D.Rotation().Yaw;
	// on their feet they turn to face it (the head alone reaches +-60)
	if ((P.Pose == LP::EPose::Stand || P.Pose == LP::EPose::Look) && FMath::Abs(FMath::FindDeltaAngleDegrees(Yaw, ShowYaw)) > 45.f)
	{
		Yaw = ShowYaw;
	}
}
Body->SetMannerSky(bSkyRow, ShowYaw);
// ANpcBody::DriveManner, with the other FBody fields:
B.bSkyDir = bMannerSky && (M == EManner::LookSky || M == EManner::PointSky || M == EManner::Photo);
B.SkyYaw = FMath::FindDeltaAngleDegrees(Facing, MannerSkyYaw);   // + to the right, as FBody wants
// Festival/LyudFestival.cpp:3019 (its owner): People->SetSkyShow(FireworksName, bFinale ? 1.f : 0.8f, 8.f, Launch);
```
- Note: Def->bSkyShow is only set on the sky_show rows. A sunset photo (not a sky-show row) keeps looking straight ahead,
  as it should. Bodies that aren't the life's (cable car, hall) never set it.

### LOW - PeopleLife.cpp:3095 DriveManner: `if (M >= EManner::SailRig) bMannerLeft = false;` now also covers KeepTime/Serve
- A left-handed seller holds the mug in the right hand. This is consistent (the gesture's main hand follows bMannerLeft),
  so nothing looks wrong, but the intent was the sail clips only.
- Suggested: `if (M >= EManner::SailRig && M <= EManner::SailCheer)`.

### NOTE - no instrument props (blender/humans/props.py owner): needed for the band now and the weekend fair's musicians
- For a real "playing" gesture: SM_Prop_ for a trumpet/cornet (EHold::Pointing to the mouth), a tuba/baritone horn (two
  hands, bell up), an accordion (TwoHands, bellows), a drum with sticks. Each needs an EProp, an EHold and a BodyGestures
  case. Then band_play rows can pick per person (an "instrument" per persona or by seat).
- Until then, keep_time is the honest fallback. It is also the manner to give the weekend fair's musicians.
- For fair vendors (candy apples, drinks), `serve` (with cup) fits a drinks seller. A candy-apple seller needs its own
  prop; don't reuse cup.

### NOTE - docs/town_manners.md (docs owner): list keep_time and serve among the manners
- keep_time: band_play / ship band.
- serve: vend_kvass, prop cup.

## mannersim (rebuilt walk grid in Saved/PeopleSim/animals; the committed animal_world.bin is an LFS pointer)
- Baseline: this round's tree, with HEAD's manners.json and HEAD's mannersim.cpp. One FAIL, PeopleSim's known one: "a
  grown-up goes out with the child who goes out to play (28 of 325)".
- After, with all of the above: the same single FAIL (28 of 325). Every other check passes, including the new one: keep_time
  9.0 and serve 4.1 person-hours on the hot Sunday (the band's 8 x 2 h is shared with sway and hands_back).
  manners.json reads clean (121 rows, was 116). The first five days match the baseline exactly: 1880 waves, 3657
  goodbyes, 13093 glances, 2568 umbrella-minutes, 1939 cover-head.
- The compile with run.sh's flags (-Wall -Wshadow -Wunreachable-code-loop-increment) prints no warnings.
