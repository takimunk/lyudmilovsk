life2: round 2 (2026-12-12). Owned: PeopleLife.cpp/.h, LyudHandOff.cpp/.h, PeopleSim.cpp/.h, Animals/LyudPets.cpp/.h.

## Review of the round-1 diff (fefafe47) in my files

No compile errors found. Checked:
- New ANpcBody calls (SetTalkTurn, IsChattering, SetComputerClip, HandsFull, GetWearer): declared in PeopleLife.h, signatures
  match their uses, const-correct (IsChattering/HandsFull/GetWearer const, called on const ANpcBody*). Nothing outside
  PeopleLife.cpp/LyudHandOff.cpp calls them.
- Members the new code reads exist (TalkTurn int8, Wearer, bLookHeldOff, RecentSpeed, ComputerStyle/WorkStyle, Clips TMap,
  PoseProp, MannerPropKind). LyudGesture::HoldOf/EHold come from BodyGestures.h, already included.
  ULyudBodyAnimInstance::StyleOfClip is static; ClearLookCandidate and SetLookCandidate exist.
- -Wshadow: the new locals (TalkLo, PairKey, MateBody, TurnTold, SpeakRole, ListenRole, ComputerName, Taker, bReworn, Hold in
  HandsFull) clash with no member or outer local. In TickHeroGives, the inner `Body` is in a block that closes before the
  outer `Body` is declared, so it does not shadow (and the code was like that before).
- Operator precedence in the pair key and the `bLoSpeaks == (...) ? 1 : 0` expression is as intended. ShakeHead is in
  clips.json.
- Logic: no slips found. The bed-side ShownPos/Facing, the snapped gait speed, and the wearer checks in the hand-off are
  consistent.

## Defects

1. MED, PeopleSim.cpp:4441 / :4497 (clips.md #10). FIXED.
   - Correction to clips.md: EPose::Work is used only by `work_booth`, which is the owner at his booth (the booth slot is a
     chair, height 0.47). The clerk is `computer` and already had proper transits.
   - Seen: the owner sat down with 0.5 s of the 2.4 s SitDown, then dropped into the chair. Leaving had no StandUp: he went
     from the seated loop straight to walking, at the approach point.
   - Fix: Settling for Work now takes SitSeconds. Leave gives Work a Leaving transit (SitSeconds) like the other seats, so
     Finish still puts him at the approach afterwards.
   - Peoplesim `test`: all ok, against an all-ok baseline (HEAD sources, grid rebuilt into /tmp). Only the RNG-driven
     numbers moved.
2. MED, PeopleLife.cpp Drive bSeat (~3896). FIXED.
   - Seen: Work at Transit 0 wasn't counted as seated, so a drawn owner at the booth (no ABoothOwner in the level) sat at
     floor height with no seat lead. As SitDown ended, the body slid 30 cm forward.
   - Fix: Work is now in bSeat, as Computer is.
3. MED, PeopleLife.cpp Present (~1236), the owner's hand-over to ABoothOwner. FIXED.
   - Seen: the body was hidden while Settling too, so the owner walked up and vanished, and ABoothOwner popped in seated.
     On leaving, the body popped up standing at the approach.
   - Fix: only Doing hands over to ABoothOwner. The body now does its own SitDown and StandUp at the chair, and the swap
     happens seated to seated.
   - Remaining, for the BoothOwner owner: if he is at the window when his hour ends, SetAway(true) hides him there and the
     life's body stands up at the chair. That is a jump of about 1 m, smaller than the old jump to the approach. A fix would
     hold the hand-back until State == Seated.
4. HIGH, PeopleLife.cpp Drive (~3866), for station hall callers. FIXED in my file.
   - Seen: the station buffet's barista (StationLife BaristaPose -> EHallPose::Work -> EPersonPose::Work at a standing
     counter, SeatHeight 0) played the seated Office PC loops, "typing" in a squat at the counter. This is the same bug as
     the cook (callers.md).
   - Fix: Drive turns Work with no seat (SeatHeight <= 0, Transit 0) into Stand.
   - Suggestion for the LyudStationHall/StationLife owner: map the barista's "wiping, stacking" to Stand (or to a manner)
     at the source.
5. MED, PeopleLife.cpp Present (~1428), glance aim (gestures.md). FIXED.
   - Fix: a glance at another person aims at their drawn body's `head` bone. When they aren't drawn, it uses an estimate:
     115 cm seated or at work, 60 cm in bed, 150 cm otherwise, x0.72 for a child.
6. MED, a left-handed dog walker's prop goes into the leash fist (gestures.md; LyudPets.cpp ~422, PeopleLife SetManner).
   FIXED.
   - Fix: new `ANpcBody::HoldLeash(Seconds = 0.5)`, which LyudPets calls every frame the leash is in the left fist.
     - While it holds, SetManner sets bMannerLeft to false: the prop, its placement, the gesture and ReachHandBone go to the
       right hand.
     - DriveManner makes no reach with the leash hand when the right holds a prop.
     - HandsFull() reports full (leash plus a prop), so the hand-off waits.
     - ResetForNewPerson clears it.
   - The leash itself stays left, because the dog walks at the left heel (AnimalPetsSim HeelSide).
   - Not done: a left-hander's prop jumps from the left hand to the right as the leash is taken up at the door. It is rare
     and brief.
   - Not done: a two-hand prop (a newspaper) while walking a dog still pulls the leash hand. Manners shouldn't give
     two-hand props on a dog walk; that is PeopleManners' call.

## Files edited
- unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/People/PeopleSim.cpp
- unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/People/PeopleLife.cpp
- unreal/Lyudmilovsk/Source/Lyudmilovsk/Public/People/PeopleLife.h
- unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/Animals/LyudPets.cpp
- (LyudHandOff.cpp/.h: reviewed, no change needed)
