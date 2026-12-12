# review2: round-2 review of fefafe47 (feature-caller files) + audit of the untouched callers

Paths are under unreal/Lyudmilovsk/Source/Lyudmilovsk. Nothing was compiled (there is no Unreal here). I checked each round-1 hunk
against the declarations in the whole tree (ANpcBody in Public/People/PeopleLife.h, LyudPeople::EManner/EProp in
Private/People/PeopleManners.h, LyudPeople::FPerson/EState/EBikeAct in Private/People/PeopleSim.h, ULyudBodyAnimInstance,
UPeopleLifeSubsystem::GetShownBody/Get, ULyudBikeSubsystem::TraceGround, ULyudFishingState::Cook). tools/check_unity_names.py
is clean after my edits (325 files, 0 duplicated, 0 shadowed).

## Compile review of fefafe47 (my files): no compile errors found
- LyudGarden.cpp/.h: TickNeighbourWork is declared, and its SetManner/Drive/LookAtPoint calls match their signatures.
  EManner::Dig/Weed/Water and EProp::Spade/WateringCan exist. PeopleManners.h is included, and so are LyudMath::Hash32 and
  Engine/StaticMesh.h. The spade and the can are UPROPERTY(Transient), and SM_Prop_spade/SM_Prop_watering_can exist in
  Content. LoadObject runs once per spawn, not every frame. No -Wshadow names (Now, H, M, P, Tool, Order are not members).
- LyudRestaurantKitchen.cpp: World is a local of TickKitchen, and Pawn.h and PlayerController.h are included.
  bCooking is still used, so there is no unused-variable warning. LyudRestaurantWaiter.cpp: TrayWorld stays const and
  uses IsHidden, which ANpcBody::SetShown sets through SetActorHiddenInGame. Actor yaw + 90 matches Drive's
  `Facing - 90`. TrayWorld is read only after WaiterBody->Drive in the same tick (lines 370-381), so the tray is not one
  frame behind.
- LyudFriends.cpp: only a Transit value changed. LyudFriendsTalk.cpp: the FPerson fields (State, HoldFor, BikeMode,
  Bike, Pos, Yaw in degrees in the sim's metres) match PeopleSim.h. The sim's Going step resets Yaw from the path
  (PeopleSim.cpp ~4243), so the person turns back once the hold ends.
- TownTalk.cpp: ANpcBody::Mesh is public, and SkeletalMeshComponent.h is included. The lambda captures nothing; it uses
  only a function-static FName, which is legal. Read is a float.
- CounterTrade.cpp: GetShownBody is const and checks the index. `People` does not clash with anything (IsOpen's `People`
  is in another function).
- LyudTransport.cpp/.h: RiderBook is a UPROPERTY in a UCLASS, and Engine/StaticMesh.h is included.
- LyudBikeSubsystem.cpp: the lambda captures this, &P, Body and DeltaTime. Its locals (Foot, GroundZ, bGoing) are not
  declared before it, and TraceGround is const. On the OnFoot path, DriveBike(nullptr) returns before `Clock +=`, so the
  clock does not run at twice the speed.
- LyudTrainPassenger.cpp: Body is a TObjectPtr<ANpcBody>, and Hero->GetPawnViewLocation() is an APawn method.
- BoothOwner.cpp/.h: PlayedLength and SharedClips() are declared, and SharedClips is const. FCString::Strcmp on TCHAR
  literals is fine. The one-shot length is right: ShownRate adds the per-person jitter only to loops.

## Logic defects found in round 1's changes

### MED - Private/BoothOwner.cpp (StandingUp end ~286, SittingDown entry ~127): FIXED
- What the player sees: at the end of standing up, the owner pops 30 cm forward and then slides back over the blend
  (~0.3 s). At the start of sitting down, he pops 30 cm back and then slides forward again.
- Cause: round 1 got the end positions right (StandSpot at 30 cm, the seat point for SitDown), but it still put the body
  there at once. The cross-fade starts from the old clip's pose, which already holds the clip's own 30 cm step. Moving the
  component 30 cm at that moment doubles the step until the blend is over. ANpcBody avoids this by easing the actor with
  its seat lead (SeatLeadK, smootherstep, 0.5 s when standing up and 0.3 s when sitting down).
- FIXED: a visual slide, StartSlide/SlideNow plus SlideOffset/SlideFor/SlideAge in BoothOwner.h. The logical point is
  set at once, and SetPose draws the body at Pos plus the rest of the offset. The rest is eased out with smootherstep,
  over 0.5 s after standing up and 0.3 s into sitting down, the same as ANpcBody. Tick moves the slide on, and
  Enter(Seated) and SetAway cancel it. Without the shared clips nothing changes.

### LOW - Private/People/CounterTrade.cpp:~269/282: FIXED
- What the player sees: the hero asks for his fish to be cooked without the money. The seller holds out a hand for the
  fish anyway, while the line says "not enough money".
- FIXED: bFishTaken (set when SellAll > 0, or when Cook returns true) controls ReachToward.

### LOW - Private/People/LyudFriendsTalk.cpp:~371: FIXED
- `Held.Bike < 0` also left out people who were walking to take their bike (Bike set, BikeMode 0, BikeAct None). The
  life drives those people on foot (PeopleLife.cpp:1402), so they still talked over their shoulder. The condition is now
  `BikeMode == 0 && BikeAct == None`.

### Checked, OK as round 1 left it
- Garden work cycle: it never gets stuck. When the hero comes up during a task, the end is brought to now + 0.6 s (Min,
  not reset every frame). While he stays, there are 2 s breathers. When he leaves, the next task starts within 2 s. A
  missing tool turns the task into weeding. On a breather M is None, so the tool mesh is cleared and nothing stays in
  her hands.
- Waiter tray: it follows the shown body (see above). Hidden, it falls back to the logic point.
- Talking to someone stopped on the street: they face the hero smoothly through Drive's DampAngle, the head
  look-at is refreshed every 0.25 s, and they turn back to the route afterwards.
- BoothOwner 30 cm: Max(StandOffset, 30) is used only with the shared clips. PlayedLength = length / rate is right
  because one-shots get no jitter.

### NOT FIXED (low, noted)
- BoothOwner.cpp WalkTo: he turns on the spot (TurnTo, up to 1 s) while the Walk loop already plays, so he walks in
  place. This was there before round 1. Also, his walk's PlayClip is called while he is still standing (Vel 0), so
  ShownRate applies the ±7% idle jitter to the walk until the next PlayClip, which can leave a small foot slide. A
  possible fix: call Body2->SetClipRate(WalkRate) each frame in ToWindow/ToSeat, and play StandIdle during the opening
  turn.
- LyudGarden.cpp and LyudTransport.cpp: the prop meshes are loaded with a synchronous LoadObject, once per body spawn.
  This is not every frame, but it can be a small hitch the first time. Better: ask the life's prop prefetch
  (PeopleLife.cpp:2457) for them.

## Audit of the caller files round 1 did not change

### MED - Private/People/LyudYardGames.cpp:~963 (walking back after a game): FIXED
- What the player sees: a kid leaving a game more than ~6 m from where their life has them disappears halfway back.
  The life's own body then shows them metres further on.
- Cause: S.Back was a flat 4 s at 160 cm/s (6.4 m) before the body was handed back, whether they had arrived or not.
- FIXED: Back = clamp(distance / 160 cm/s + 1.5 s, 4, 12) s, set when the walk back starts.

### LOW - LyudYardGames.cpp:977: NOT FIXED
- The walk back uses a flat 160 cm/s. For a kid (scale ~0.7) that is over Drive's run threshold (190 × S), so they jog
  back. That is fine for kids. An adult in a yard game would walk at 160 cm/s on the walk clip clamped to rate 1.3, so
  the feet slide a little. Scaling the speed by GetBodyScale(), or using 130 for grown-ups, would fix it. Left alone,
  because yard games are kids'.
- Hop/Jump lift the whole body with standing legs, because there is no jump clip (already in callers.md).

### LOW - Private/People/CounterService.cpp:258, 288: NOT FIXED
- The nod on opening and the point when the change is given go through Life->ReactManner. That does nothing for a body
  the life does not drive: ReactManner needs the life's own body for that id, and it is hidden while presented
  externally. So station-hall servers (Extras registered with RegisterBody) never nod. Setting a manner directly on such
  a body would leave it stuck unless the hall's driver clears it, so the fix belongs with the hall's owner: a
  NodFor(Seconds) on ANpcBody, or the hall calling SetManner each frame.
- `point` while the change is put down: the ReachTo that ULyudHandOff starts at CoinsIn <= 0.45 takes over the same arm,
  so the change is put down by the hand that was pointing. That is acceptable.

### Private/People/LyudStreetLife.cpp: nothing to fix
- It builds street props only. No body is driven here (grep: no Drive, SetManner, LookAt or PlayClip). The street
  people's animation is data (manners.json).

## Files edited (round 2)
- Private/BoothOwner.cpp, Public/BoothOwner.h
- Private/People/CounterTrade.cpp
- Private/People/LyudFriendsTalk.cpp
- Private/People/LyudYardGames.cpp
