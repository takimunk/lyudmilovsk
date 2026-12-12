rev-gest: round 5 review of `git diff 47f5758f HEAD` for BodyGestures.{h,cpp}, PeopleManners.{h,cpp}, manners.json,
tools/mannersim, tools/ship/cruise_people.py, PeopleSim.{h,cpp}, LyudFestival.cpp, LyudWinterPlay.cpp, docs/town_manners.md.

## Suites (run once at the end, after my edits)

- mannersim: built with clang++ -Wall -Wshadow (run.sh's flags: PeopleManners, PeopleSim, Friends, PeopleDays, AnimalSim,
  RailRun). No warnings. Run from /tmp/mroot, a mirror root of symlinks with /tmp/life2/animals/animal_world.bin in
  AnimalsData (the committed file is an LFS pointer).
  - Result: 1 FAIL. It is the known one more4 reported: "a grown-up goes out with the child who goes out to play
    (28 of 325)". Everything else is ok.
  - The round's new checks pass: "every manner has a row" (throw exempted), "a throw can be asked for, with no row of its
    own" / "... and is over within the second", "every manner is seen", and "on a hot Sunday the band keeps the beat and
    the kvass seller pours (9.0, 4.1 person-hours)". manners.json reads clean (121 rows).
- peoplesim `test` (LYUD_ANIMALS_DIR=/tmp/life2/animals): all ok, 131 checks. This matches life2/life3.
- tools/check_unity_names.py: 325 files, 0 duplicated names, 0 shadowed.

## Consistency checks (no defect found)

- EManner and the names:
  - The enum has 57 manners. MannerNames had 57 names, ending keep_time, serve, throw.
  - The array was sized [NumManners], so a missing name would silently be a null and crash MannerFromName's compare. It
    is now unsized with a static_assert (see 2 below).
- ClipFor:
  - The Sail table is static_asserted against SailRig..SailCheer, and the range is `<= SailCheer`. KeepTime, Serve and
    Throw get no clip, which is correct.
  - PeopleLife.cpp:3173 (bMannerLeft forced right-handed) uses the same closed range.
  - PeopleManners.cpp:1311 counts `>= SailRig` as busy. That deliberately includes keep_time, serve and throw.
- Switches:
  - BodyGestures::Eval handles KeepTime, Serve and Throw.
  - PeopleManners has no exhaustive switch over EManner. React, Update and DefOf are null-safe for Throw, whose row is
    RowOf = -1.
  - The dev Forced cycle (PeopleLife.cpp:4499) can reach Throw. Its row is null, so this is safe (it just loops the
    0.9 s envelope's start).
- manners.json:
  - It parses. Every id is a real manner and every prop a real EProp.
  - Every doing/going/after activity exists in activities.json or ship_activities.json.
  - `tools/ship/cruise_people.py` manners_text() regenerates the committed file byte for byte. It is idempotent, and the
    forced suitcase/torch rows come before the umbrella rain row, as the town's work rows do.
- Sign conventions after sign3's flip:
  - Apply now does yaw −, roll +, pitch about X. In component space (face +Y, left +X) that makes positive HeadYaw,
    HeadRoll and SpineRoll all go toward the left.
  - MainSide is −1 for right-handers, so it points to the main hand's side.
  - I checked every setter against Apply:
    - ScratchHead and PhoneCall roll toward the hand.
    - CheckWatch yaw goes to the main side, where the other wrist crosses.
    - Torch's look follows the beam (Out +12·Sw on the main side, yaw MainSide·Sw).
    - Mop: both hands, the spine roll and the main side all go the same way.
    - SkipStone drops the throwing shoulder.
    - CarryBag leans away from the bag.
    - Throw drops the shoulder in the wind-up and brings it over in the follow-through.
    - Sway, KeepTime, Piano, Doze and Paint are symmetric or sign-free.
  - The sky bearing: PeopleLife passes FindDeltaAngleDegrees(Facing, ShowYaw), which is + to the right. Eval negates it
    to get "left", and PointSky picks the arm on the show's side. All consistent.
- Left-handed mirroring:
  - Every new goal goes through Side(), which mirrors Out, and through M/O.
  - KeepTime and Serve follow the person's handedness. Only the sail clips are forced to the right.
- The throw's hand frames: Fingers and Palm are orthogonal at all four key poses (hold, back, release, through).
- -Wshadow in the new Eval cases: the locals (W, Wind, Whip, Hold, Back, Out, Beat, Rest, Pat, Pour, Hand, A, PS, ...)
  clash with no outer local, parameter or member. SkipStone's local `Throw` lives in a braced case, apart from
  EManner::Throw (a scoped enum).
- LyudFestival: SetSkyShow(FName, float, float, const FVector&) matches. Launch is ALyudFireworks' member.
- LyudWinterPlay:
  - ANpcBody is declared in People/PeopleLife.h, which is included, and LookAtPoint(const FVector&, float) exists.
  - ReactManner(int32, FName, float) takes TEXT("throw") through FName's implicit constructor.
  - WorldTime and MannerClock both run on DeltaTime seconds, so the 0.5-0.3 s window and the 0.9 s throw are in the same
    units.
- PeopleManners Passing: the reply React(B, ..., Clock + Beat) starts in the future. T < 0 gives Envelope 0, so nothing
  is drawn during the beat. mannersim checks the reply.

## Defects

1. MED - PeopleSim.cpp:3572 (FWorld::Start): a HoldStay left standing across a load or a clock jump. FIXED.
   - What a player sees: the club's owner is up at his booth's window (held by HoldStay) when the game is loaded, or the
     clock jumps (Dev time, Resettle). He starts his next activity, his bed say, with bStayHeld = true and StayFor = 600.
     About 10 sim minutes in, he is called off it for no reason.
   - Cause: only Leave clears StayFor and bStayHeld. Resettle sets everybody to Idle and Start begins the next activity
     without a Leave. In the Doing case, `bGo || P.bStayHeld` is then true from the first tick.
   - Fix: Start clears both fields, next to its other "nothing of the last one" resets. Every new activity begins
     unheld. HoldStay is only given while Doing, so nothing legitimate is lost. peoplesim test is still all ok.
2. LOW - PeopleManners.cpp:13/20: MannerNames was sized [NumManners]. FIXED (hardening).
   - Risk: a manner added to EManner without its name would compile, leave a null name, and crash MannerFromName's
     `S == nullptr` compare. This round added three names.
   - Fix: the array is now unsized, with `static_assert(sizeof/sizeof == NumManners)`.
3. LOW - BodyGestures.cpp:596 (KeepTime): the nod ran against the beat. FIXED.
   - What a player sees: the band's musicians dip the head while the patting hand goes up, and lift it as the hand lands.
     The nod looks off the beat.
   - Cause: the old line was `HeadPitch = -4·max(0, sin Beat)`. The pat is `max(0, sin Beat)` (hand up) and lands at
     Beat = π.
   - Fix: `-4·max(0, -cos Beat)`, so the bottom of the nod is at the pat's landing.
4. LOW - LyudWinterPlay.cpp:1952: a throw wound up with no ball. FIXED.
   - What a player sees: a child within LeaveM (40 m) but outside FightRadius (26 m) does the overarm throw every few
     seconds and no ball flies.
   - Cause: Due() skips a throw beyond FightRadius, but the 0.5-0.3 s window asked for the throw manner without that
     check.
   - Fix: the window asks only when GetActivityState puts the child within FightRadius, the same test as the throw.
     The new locals are prefixed Kid* to avoid -Wshadow; there are no clashing members.
5. Docs - docs/town_manners.md: `throw` added. DONE.
   - It goes in a new bullet for one-shots with no row: timing, the hand path, left-handers, refused while running, busy
     in Passing.

## HoldStay: can somebody get stuck? (PeopleSim + PeopleLife.cpp:1259)

The sim never lets a renewed hold run out by itself. PeopleLife renews it every frame (600 s) while ABoothOwner::IsUp().
I traced each way out:
- Normal: hour over → Time >= Until → bStayHeld → SetHourOver(true). From any state ABoothOwner goes ToSeat →
  SittingDown → Seated. IsUp is then false, so HoldStay(0) runs and he leaves the next tick (StandUp from the chair).
  Fine.
- The player keeps the shop screen open at the window: AtWindow waits for him on purpose, bounded by the player.
- PeopleLife stops presenting (life off, Shutdown): Shutdown calls Owner->SetAway(false) and nulls Owner. With no more
  renewals, StayFor (at most 600) only drains while bGo/bStayHeld, so he goes at most 600 sim s late. Bounded.
- NOT FIXED, LOW, for the PeopleLife owner. PeopleLife.cpp:1253/1259 tests `if (Owner && ...)` on a
  TObjectPtr<ABoothOwner>.
  - If the booth's actor is destroyed while he is up (streamed out, level change), Owner is non-null but garbage until
    the next GC. IsUp() keeps reading the dead actor's last state (up), and the hold is renewed until GC nulls the
    pointer. After that it drains within 600 s. With garbage elimination off it would never be nulled: he'd be held
    forever and SetHourOver would write into a dead actor.
  - Suggested: `if (IsValid(Owner) && Sl && ...)` at :1253, and the same at :1597 (`Owner->SetAway`).
- NOT FIXED, NOTE, for the PeopleLife / BoothOwner owner: ABoothOwner::Tick returns early while bAway. bAway is
  SetAway(!bOwnerHere), and SetAway(true) also Enters Seated, so IsUp is false whenever he's away. I don't see a path
  where IsUp stays true with the actor not ticking.

## Not mine / not fixed

- LOW (PeopleLife.cpp owner, ~3180 DriveManner): KeepTime is per-person phased, so a band's musicians nod out of step.
  - Why: Eval only gets T since the manner began plus the person's seed phase. No shared clock reaches it, so musicians
    started at different times keep different beats.
  - Suggested: a `float BeatClock` in LyudGesture::FBody, set from MannerClock by DriveManner, and used by KeepTime for
    Beat instead of T + Ph. Keep T for the envelope and rests. The band then nods together; the rests stay personal.
- LOW (LyudBodyAnim owner, as more4 reported): the 180 cm/s cap on gesture hands slows the throw's whip.
  - The hand passes the head at ~0.5 s, still within the 0.5-0.3 s release window. It reads, but it's soft.
- LOW (data, manners.json, not changed): in the rain a kvass seller (vend_kvass, rain "ok") gets the forced rain rows
  (umbrella / hug_self) over serve, because forced rows win. Arguably right, since nobody buys kvass in the rain. Noted
  only.
- Note: manners.json has `carry_bag` san_arrive/san_depart (suitcase, then bag) and the rake_leaves rows (rake, broom,
  mop) as several forced rows for the same activity. "The first such row wins", so the later ones look dead unless
  ForcedFor picks among them. This predates this branch; I didn't check further.

## Files edited

- unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/People/PeopleSim.cpp (Start: hold cleared)
- unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/People/PeopleManners.cpp (MannerNames static_assert)
- unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/People/BodyGestures.cpp (KeepTime nod phase)
- unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/Winter/LyudWinterPlay.cpp (throw only within range)
- docs/town_manners.md (`throw`)
