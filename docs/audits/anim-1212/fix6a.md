# fix6a: round 6 findings (PeopleLife, BoothOwner, seated talking pairs)

Owned and edited: Private/People/PeopleLife.cpp, Public/People/PeopleLife.h, Private/Transport/LyudStationHall.cpp (the
one feature that drives a seated talking pair with no turn). Not edited: BoothOwner.cpp/.h (the fix belongs in the life's
hold, in PeopleLife.cpp). Tree left compiling-clean as far as can be checked here. tools/check_unity_names.py reports 325
files, 0 duplicated names and 0 shadowed. No sim or manners file was touched, so no suite was run.

## 1. rev-rest: ResetForNewPerson and a feature's arm pose: already covered, comment added (LOW)
- Where: PeopleLife.cpp ANpcBody::ResetForNewPerson (~3575).
- Finding: it already calls ULyudBodyAnimInstance::ResetForNewPerson, which sets `BikePose = FBikeRiderPose()`
  (LyudBodyAnim.cpp:936, since be29bc72a and in HEAD). BodyFor calls it on every pooled hand-off (PeopleLife.cpp:1087).
  So a reused body does drop SetBikeRider's weights. rev-rest's "PeopleLife.cpp never calls it" is not right.
- What does remain: a feature that keeps posing the old body after the hand-off has to stop that itself. The restaurant
  now does this (rev-rest's own fix). GetWearer() is the hook for that.
- FIXED (doc only): a comment at the call says that it clears the feature arm pose and that later posing is the
  feature's job.

## 2. rev-gest: the band's musicians nod out of step: FIXED, no BodyGestures change needed (LOW)
- What a player sees: musicians of one band nod and pat on different beats, because each started keep_time at a
  different moment.
- Cause: in BodyGestures.cpp KeepTime, `Beat = T*10.47 + Ph`. T is the time since that person's row began, and
  Ph = (Seed % 628) * 0.01.
- Fix (PeopleLife only):
  - Present: for a KeepTime row it calls the new `ANpcBody::SetMannerBeat(fmod(St.Start*10.47 + BandPh, 2pi))`.
    BandPh comes from a hash of P.Place.
  - DriveManner takes the value (one Drive only) and, for KeepTime, sets `FBody.Seed = floor(phase*100)` (0..627).
  - Eval's Beat is then MannerClock*10.47 + BandPh, the same for everyone at the place.
  - Rest (`Trip(T+Ph)`) stays per person, because it depends on the start time.
  - ResetForNewPerson clears the value.
- Error: the phase is quantised to 0.01 rad and the 6.28-vs-2pi difference adds 0.003 rad (under 1 ms of beat).
- For fix6/var6 (BodyGestures owner): nothing is required. If you later add a cleaner `float BeatClock` to FBody, use
  `Beat = Body.BeatClock * 10.47f + BandPh` in KeepTime. DriveManner would then set `B.BeatClock` from the manners'
  clock, which needs a new setter from PeopleLife, so tell the PeopleLife owner. Until then, don't change KeepTime's
  `T * 10.47f + Ph` form, because this fix relies on it.

## 3. rev-life: seated talking pairs with no SetTalkTurn sit idle: FIXED in LyudStationHall.cpp (LOW-MED)
- Scope: I checked every caller of Drive( outside PeopleLife and the excluded files.
  - Bikes, garden neighbour, yard games, kitchen and waiter: standing or walking only.
  - LyudFriends host: seated and alone with the hero, talking through Chatter. Fine.
  - Train: the conductor stands and talks through Chatter. Fine.
  - Cable-car cabins (LyudTransport): seated riders have no talk act (ECabinAct is Sit, Read or Window), and their
    lines go through Chatter. They are not a talking pair, so I left them unchanged (LOW: a cabin of strangers now sits
    quietly).
  - Station hall: this is the real case.
- What a player sees: in a cable-car station hall, "a word with the neighbour" on a seat (HallPose Talk at a
  Seat/TableSeat) was mapped to Sit by PoseAt. Since round 1 a seated body plays SitTalk only with a turn, so those
  pairs sit idle and never talk.
- Fix:
  - PoseAt keeps Talk on a seat.
  - DriveBody plays it as Sit. It finds the nearest seated Talk passenger within 1.8 m and gives SetTalkTurn using the
    life's own pair rhythm: two sines on world time, keyed by the pair's slots and the station, so both sides agree.
  - The one saying a TownTalk line (Chatter) gets the turn.
  - Each one's head goes to the other's (LookAtPoint, 0.5 s, every frame).
  - A lone seated talker sits quiet, as before.
- I checked every other read of P.Pose / BasePose in the hall: none tests a passenger for Talk; only the barista's line
  535 does.
- Known limit: with three talkers in a row the middle one pairs with only one neighbour. That's acceptable.

## 4. rev-life edge: the booth owner vanishes at the window: FIXED (LOW)
- Where: PeopleLife.cpp Present, the owner branch (~1260).
- Cause, more exactly than rev-life put it:
  - HoldStay is given again every frame while he is up, so a long-open shop screen alone can't run it out.
  - StayFor only falls by the sim's step between two Presents. Tick catches up at most 900 s in one frame (after a
    hitch, or at the developer's time scale).
  - A 600 s hold could therefore run out inside one frame. The sim then made him leave, SetAway(true) hid him at the
    window with the shop still open, and the life's body stood up at the chair.
- Fix: the hold is 1200 s, longer than the most the life is stepped in one frame. The hand-back now always waits
  until he is seated (IsUp false gives HoldStay 0, then Leave, then the life's StandUp at the chair). A clock jump or a
  load still resettles him, which is right.
- Not done: closing the shop screen when he goes away. ULyudInventoryUI has no notion of whose shop is open, so closing
  it from SetAway could close the hero's own inventory.

## Files edited
- unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/People/PeopleLife.cpp (keep_time band beat, owner hold 1200 s,
  ResetForNewPerson comment)
- unreal/Lyudmilovsk/Source/Lyudmilovsk/Public/People/PeopleLife.h (SetMannerBeat, MannerBeatPh)
- unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/Transport/LyudStationHall.cpp (seated hall talk pairs: turns and looks)
