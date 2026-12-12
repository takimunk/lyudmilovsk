life3: round 3 (2026-12-12). Owned: PeopleLife.cpp/.h, PeopleSim.cpp/.h, Festival/LyudFestival.cpp (the fireworks' SetSkyShow
call), BoothOwner.cpp/.h. Paths are under unreal/Lyudmilovsk/Source/Lyudmilovsk. Nothing could be compiled here (no Unreal).
PeopleSim: `tools/peoplesim/run.sh test` all ok (131 checks), run with LYUD_ANIMALS_DIR=/tmp/life2/animals (the grid life2 rebuilt;
the committed animal_world.bin is an LFS pointer). The compile with run.sh's flags printed no warnings. tools/check_unity_names.py:
0 duplicated, 0 shadowed.

## FIXED

### MED - PeopleLife.cpp Present (~1428) + RefreshSkyShow (~2760) + DriveManner (~3150): sky shows had no direction (scenes2)
- Seen: at the fireworks, the aurora or a rainbow, people looked up, pointed and photographed straight ahead of wherever they
  happened to face, sometimes with their backs to the show.
- Fix: the plumbing scenes2 proposed, checked against the current file.
  - PeopleLife.h: `SetSkyShow(What, Strength, Seconds, const FVector& At = FVector::ZeroVector)`. The default keeps the old
    3-argument calls compiling (the console's lyud.People.SkyShow, Blueprints). UHT accepts FVector::ZeroVector as a default.
  - New members: TimedShowAt, SkyShowAt, SkyShowDir, and ShowSky, a weak pointer to the ALyudSky. ShowSky is found like
    RareSky, retried every 5 s while it is missing.
  - RefreshSkyShow decides the direction:
    - the timed show (the fireworks) uses its launch point;
    - the aurora's direction is due north (`BearingDirection(0).GetSafeNormal2D()`);
    - a rainbow's direction is away from the sun (`-SunDirection()`, horizontal);
    - otherwise there is none.
  - Present, after SetManner: only on a row with `Def->bSkyShow`, the show's world yaw is worked out from the body's point.
    Standing or looking people more than 45 degrees off turn to face it. `ANpcBody::SetMannerSky(bOn, WorldYaw)` passes it on.
    A body exactly at the launch point (zero direction) gets no direction.
  - DriveManner: for LookSky, PointSky and Photo, `B.bSkyDir` is set and `B.SkyYaw = FindDeltaAngleDegrees(Facing,
    MannerSkyYaw)`, positive to the right, as FBody wants. ResetForNewPerson clears bMannerSky.
- Festival/LyudFestival.cpp:3020 ALyudFireworks::Fire now passes `Launch`, its launch point member.

### LOW - PeopleLife.cpp DriveManner (~3140): `M >= SailRig` also forced keep_time/serve to the right hand (scenes2)
- FIXED: `M >= EManner::SailRig && M <= EManner::SailCheer`.

### MED - BoothOwner + PeopleLife + PeopleSim: the owner's hour ending while he is at the window made him jump ~1 m (life2)
- Seen: SetAway(true) hid ABoothOwner at the window. The life's body appeared at the chair, standing up.
- Cause: the sim can end the hour (Until, a duty, a need) at any time. The life hands back as soon as it does.
- Fix: the hand-back now always happens seated.
  - PeopleSim: new `FWorld::HoldStay(Person, Seconds)` and `FPerson::StayFor` / `bStayHeld`. While a hold is on, a Doing
    person whom something would call away stays; bStayHeld latches this, because Interrupt fires only once. When the hold is
    let go they leave at once. Leave clears both. No other caller; tests unchanged.
  - PeopleLife Present (owner at the booth): `S.HoldStay(Id, Owner->IsUp() ? 600 : 0)` every frame, and
    `Owner->SetHourOver(P.bStayHeld || S.Time >= P.Until)`.
  - ABoothOwner: `SetHourOver(bool)` and `IsUp()` (State != Seated). With the hour over, he:
    - doesn't stand up for the hero;
    - turns back to the chair if he is on his way to the window;
    - leaves the window at once, unless the shop screen is open while the hero is still at the window;
    - ignores calls on his way back.
    He sits down, IsUp goes false, the hold is let go, the sim leaves, and SetAway hides him seated while the life's body
    does its StandUp at the chair. SetAway clears bHourOver.
  - The hold only lasts while he is up. Up with the hour still running, he serves as before, and a duty or need waits until
    he sits down, which is at most ReturnDelay after the hero walks off.

### LOW - BoothOwner.cpp WalkTo / Enter(ToWindow, ToSeat): he walked in place while turning on the spot (review2)
- Fix: ToWindow/ToSeat start on StandAnim (bStepping = false). WalkTo plays WalkAnim only with the first real step.
  - It goes back to StandAnim if he has to turn again (the hero calls him back mid-way, a 180).
  - It also goes back to StandAnim on arrival, so the last turn to the chair before SitDown is a turn while standing, and
    SitDown blends from standing, not from a walk.
  - Play is called only on a change, so the single-node fallback doesn't restart clips every frame.

## NOT A DEFECT (checked)

### review2: the booth owner's walk may get the ±7% idle tempo
- People/LyudBodyAnim.cpp already handles this. PlayClip/SetClipRate store AskedRate. Every update (after UpdateBody's Vel)
  applies `ShownRate(AskedRate, bLoop)` again, and ShownRate leaves the rate alone for a loop on the move (bOnFeet and Vel >
  20 cm/s). Play sets SetOnFeet(true) in ToWindow/ToSeat. With the change above the walk starts as he starts moving. Vel
  passes 20 cm/s within about 3 frames, so the jitter lasts only those frames. No change is needed in LyudBodyAnim.

## Notes for others
- docs (owner): docs/town_manners.md could say that sky-show rows now look, point and photograph toward the show: the
  fireworks' launch, the aurora to the north, a rainbow opposite the sun. Standing people turn to it when it is more than 45
  degrees off.
- Remaining small case: if the sim moves the owner off the booth some other way (FWorld::Order from the console or dev
  mode), Leave isn't the path. bOwnerHere goes false at once and the old jump can still happen. Dev only.

## Files edited (round 3)
- Private/People/PeopleLife.cpp, Public/People/PeopleLife.h
- Private/People/PeopleSim.cpp, Private/People/PeopleSim.h
- Private/Festival/LyudFestival.cpp (one line: SetSkyShow gets Launch)
- Private/BoothOwner.cpp, Public/BoothOwner.h
