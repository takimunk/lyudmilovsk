# life4: findings (round 4), the life's looks, pose props under a feature's hands, front-door reactions, kite flyers' facing, rope turner

Paths are under unreal/Lyudmilovsk/Source/Lyudmilovsk. Line numbers are after my edits. Nothing was compiled (there's no Unreal
here). tools/check_unity_names.py: 325 files, 0 duplicated names, 0 shadowed. PeopleSim was not touched, so the peoplesim suite
was not run (the kite facing is done in Present, not in the sim).

## HIGH - Private/People/PeopleLife.cpp:1508-1517 (Present): the life's LookAtNothing wiped other features' looks: FIXED
- What a player saw: TownTalk speakers and listeners, the friends' talk, kite flyers and owners, snowball children, a counter's server
  watching the hero. Whether any of them turned the head at all depended on the tick order.
- The tick order, verified:
  - UPeopleLifeSubsystem is a ULyudTownTickableSubsystem. Tickable objects tick after all the tick groups, so Present (and Drive
    inside it) runs after every body's anim update in the frame.
  - A look candidate lasts one anim update. NativeUpdateAnimation (LyudBodyAnim.cpp:1014-1022) takes the candidate if
    bCandidateGiven, else the camera within 6 m. Then it clears bCandidateGiven.
  - A feature actor that ticks after the body's mesh, or a subsystem that ticks before the life, gave its LookAtPoint after
    this frame's update. Present's `Body->LookAtNothing()` then cleared it (ClearLookCandidate) before the next update could
    see it.
- FIXED: the else branch is gone, and a comment explains why.
  - The life's own look still ends properly. It is given every frame while St.LookAt runs. The frame it stops, the candidate
    from the frame before is used by one update and then consumed, and the head goes back to the camera or a wander.
  - Its Attend ends at the same time (Seconds = LookUntil - Clock).
  - Nothing else called LookAtNothing. The function stays, with its doc saying not to call it from the life
    (PeopleLife.h:569-573).
- Side note, left alone: ANpcBody::bLookGiven now stays true after a body's first look. Its one reader, the lying-down
  hold-off (PeopleLife.cpp ~4131), only skips a ClearLookCandidate. That clear is redundant too: Drive runs after the update,
  so the transit's false candidate is consumed by the next update anyway.
- For others (NOT mine): a feature that wants a held look must give LookAtPoint every frame. A look given once every N
  seconds is one update long. CounterService.cpp gives its look at the hero every 0.5 s. That mostly works only because
  Attend keeps bAttending and the default candidate is the camera within 6 m.
  - LyudCityThings' counter talk page (hall3.md) can now give `Body->LookAtPoint(HeroEyes, 0.5f)` every frame while the page
    is open.

## HIGH - PeopleLife.cpp:4155-4160 (ANpcBody::Drive) + Public/People/LyudBodyAnim.h:215-217: the Eat clip's spoon in a hand a feature poses: FIXED
- What a player saw: restaurant guests held the menu card, the restaurant's fork, or rested their hands on the table with the
  life's spoon still in the right fist.
- Cause:
  - LyudRestaurantGuests.cpp poses the hands through ULyudBodyAnimInstance::SetBikeRider, with hand weights (:423-456), and
    resets it with a default FBikeRiderPose when they leave (:304, :52).
  - Drive (called from Present, after the restaurant's actor tick) still placed the Eat pose prop.
- FIXED:
  - New `ULyudBodyAnimInstance::HandsPosed()`: true when BikePose is active (Weight > 0.001) and either hand has weight.
  - Drive shows no pose prop (book or spoon) while it is true, so the spoon shrinks away through FadeProp, not a pop.
  - It covers any feature that holds the hands through SetBikeRider (a cook's pan, bike bars, kite flyers' arm IK). Bikes
    and kites never meet the Read/Eat poses anyway.

## MED - Private/Transport/LyudFrontDoor.cpp:276-285, 584-592: the front door's point and wave did nothing on hall bodies: FIXED
- What a player saw:
  - At a station hall, buying the usual got no point at the cup from the barista.
  - Handing a lost thing back to a hall rider got no wave.
- Cause: `UPeopleLifeSubsystem::ReactManner` acts on the life's own body, which is hidden while the hall draws that person
  (hall3.md).
- FIXED:
  - Both now go through `ULyudCounterService::React(Pid, Body, Manner, Seconds)`.
  - For a registered hall body, ALyudStationHall's DriveBody shows it through ReactionOf/SetManner (point and wave are plain
    manners).
  - For the town's own bodies it falls back to ReactManner, as before. The life's ReactManner is still called if there is no
    counter service.
  - BuyUsual reuses its `Service` local. The lost-and-found branch uses the `Body` it already looked up through
    CounterService::BodyOf.

## MED - PeopleLife.cpp:1227-1238, 1428-1447 (Present) + PeopleLife.h (KiteFlyActs): kite flyers faced the activity spot, not the kite: FIXED
- What a player saw:
  - A town kite flyer stood the way the beach slot faced, with the kite behind or beside them.
  - The line hand's arm IK is clamped to 60 deg from the body (LyudKite.cpp KiteFlyerArms), and the head to 70 deg under a
    bike-rider pose. So the line came out of the wrong side, and they looked away from their own kite.
- FIXED: a person doing a fly_kite* activity (fly_kite, _delta, _stunt, _dragon), on their feet (Stand/Look) and not in a
  transit, is given the downwind yaw, which is where the kite flies.
  - The direction is ULyudWindSubsystem::GetMeanWind() (its slow shift is in it), asked at most once a frame and only if such
    a flyer is drawn. I didn't use GetLocalWind: its gusts would jiggle the facing.
  - The kite activities are found once by id prefix (KiteFlyActs, rebuilt only if the activity count changes).
  - Drive's facing spring (0.22 s) turns them in smoothly.
  - A manner look with bTurn, or a sky show, can still turn them afterwards, as for anybody.
- I did this in Present rather than in PeopleSim: the sim only has the wind's speed (FWorld::Wind), not its direction, and the
  sim's yaw drives nothing else here.

## LOW - Private/People/LyudYardGames.cpp:124-126: the rope turner's spine roll by the turning hand: FIXED (no visible change)
- The turning hand is always the right one here (`M = 1`, the yard kids have no handedness). -2 deg (toward the right) already
  leans toward it (SpineRoll + = left, as BodyGestures' MainSide convention).
- FIXED: the roll is tied to M, `(M == 1 ? -2.f : 2.f) * E`, with a comment. It stays correct if the turner's hand ever
  follows handedness.
- Not mine, an observation: the rope's ends come from LyudYard::RopePoint (the model), not from the turners' posed hands.
  With both turners using the right hand facing each other, check on the Mac that the rope's ends meet the fists.

## Round-3 diff review (7af6b09e) of my files: no compile or logic slips found
- LyudBodyAnim.cpp: the back twist through SafeSetCSBoneTransforms has the right types and no shadowing (TConstArrayView of one
  FBoneTransform; no function-scope I/T/W).
- PeopleLife.cpp/h:
  - The sky row's yaw: ShowYaw, SetMannerSky, and B.SkyYaw from FindDeltaAngleDegrees(Facing, ...), where + is to the right.
  - The booth owner's HoldStay/SetHourOver: Owner is a non-const TObjectPtr<ABoothOwner>, and IsUp/SetHourOver exist.
  - UHT accepts `const FVector& At = FVector::ZeroVector` on a UFUNCTION.
- PeopleSim: HoldStay/StayFor/bStayHeld. Leave resets both. The hold counts down only while they would go. Fine.
- LyudYardGames.cpp: BackCmS by body scale. Fine.

## Files edited
- Private/People/PeopleLife.cpp, Public/People/PeopleLife.h, Public/People/LyudBodyAnim.h, Private/Transport/LyudFrontDoor.cpp,
  Private/People/LyudYardGames.cpp.
