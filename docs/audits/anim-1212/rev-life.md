# rev-life: round-5 review of `git diff 47f5758f HEAD` for PeopleLife.cpp/.h, LyudHandOff.cpp/.h, LyudPets.cpp

Paths are under unreal/Lyudmilovsk/Source/Lyudmilovsk. Line numbers are as of my edits. Nothing was compiled (no Unreal
here). I checked every API by hand against its declaration. tools/check_unity_names.py: 325 files, 0 duplicated, 0 shadowed.

## Compile pass: no errors found
- APIs checked against their declarations:
  - Wind and sky: ULyudWindSubsystem::Get / GetMeanWind() const, ALyudSky::BearingDirection(double) const / SunDirection()
    (Sky/LyudSky.h is included).
  - Booth owner: ABoothOwner::IsUp / SetHourOver, FWorld::HoldStay, FPerson::bStayHeld / Until / Partner / bChild,
    LP::IsSeated.
  - Manners and gestures: FMannerDef::bSkyShow, LyudGesture::FBody::bSkyDir / SkyYaw, EManner order (SailRig..SailCheer,
    then KeepTime, Serve).
  - Body anim: ULyudBodyAnimInstance::HandsPosed / SetLookCandidate / ClearLookCandidate / StyleOfClip,
    USkinnedMeshComponent::GetBoneTransform(int32) (world space).
  - Life and pets: UPeopleLifeSubsystem::GetShownBody (LyudPets includes People/PeopleLife.h), UE_DOUBLE_PI, FMath::Sin(double).
- Header members used in inline bodies before their declaration (LeashUntil, TalkTurn, Clock) are fine in class scope.
- -Wshadow: I checked every new local in Present, RefreshSkyShow, DriveManner, Drive, HandsFull, SetComputerClip and
  LyudHandOff against the members of UPeopleLifeSubsystem, ANpcBody and ULyudHandOff, and against the outer locals. No
  clash. LyudHandOff's inner `Body` in TickHeroGives' phase-0 block closes before the outer one is declared.
- Precedence:
  - `BodyScale < 0.8f && X == FoldArms ? a : b` groups as intended.
  - PairKey's `* ^ *` groups as intended.
  - `bLoSpeaks == (Id == Lo) ? 1 : 0` groups as intended.
- UHT: `const FVector& At = FVector::ZeroVector` on the UFUNCTION SetSkyShow is accepted (life4 checked this too).

## Cross-round contradictions: checked, consistent
- **Talk turns vs chatter.** Present gives turn 1 to a pair member whose body is chattering and 0 to the other.
  - In Drive, a body told nothing (-1) and chattering speaks (1).
  - SetChatter moves the mouth for Talk unless listening, and for Sit only on its turn. ChatterUntil always wins.
  - The turn is consumed per Drive and is set only inside the throttled-Drive branch, so a body driven every third frame
    agrees with its pair.
- **LookAtNothing removed vs other look logic.**
  - The life's LookAtPoint is given every frame while it runs, and its Attend ends with it.
  - The lie-down/get-up hold-off (SetLookCandidate false in Drive) overrides any look given that frame, which is intended.
- **HoldStay/SetHourOver with the booth owner.**
  - bAtSlot is now Doing only, so the life's body plays SitDown/StandUp at the booth and ABoothOwner is shown only seated.
  - Seated to seated: the hold is 600 s while he is up, he is told the hour is over once he would have left (bStayHeld),
    and the hold is let go once he is down.
  - This agrees with the round-5 BoothOwner.cpp edits in the tree: SetAway(false) no longer clears bHourOver, plus the
    HourToldAgo watchdog.
- **HandsPosed.** Drive hides the life's book or spoon under a feature's pose. HandsFull now honours it as well (FIXED
  below).
- **HoldLeash.**
  - SetManner moves a left-hander's prop and gesture to the right hand while the leash is held.
  - DriveManner's reach is blocked when the leash and the prop take both hands (bLeashBusy).
  - ReachHandBone and HandsFull agree with that.
  - The sail clamp is now SailRig..SailCheer only, so KeepTime and Serve go by the person's hand.
- **Sky-show turn vs seated people.** The turn is applied only for Stand/Look. Talk pairs and seated people keep their
  facing and only head/arm aim (bSkyDir, + to the right, matching BodyGestures' FBody).
- **Work -> Stand.**
  - Only for Work with no seat height. work_booth's slot is 0.47 m, so it stays seated.
  - The hall and the kitchen already map Work to Stand themselves.
  - bSeat now includes Work, so a seated Work is lifted onto the chair. The ground trace already counted Work as on a seat.

## Body reuse (ResetForNewPerson + ForgetPose + SetComputerClip): no leak found
- Reset: LeashUntil, bMannerSky, TalkTurn, RecentSpeed, bLookHeldOff, ChatterUntil, bLookGiven, the props and blanket, the
  reach. Wearer++ for the hand-off.
- ForgetPose resets Role, Playing, bPlaced, bShownValid and SkateLean. Facing, SeatLeadK, ShownPos and ShownZVel snap
  because bPlaced is false.
- MannerSkyYaw is only read under bMannerSky.
- SetComputerClip re-resolves the "Computer" clip (it drops the cached one, a null included) and both styles.
- Per-person caches (DriveOwed, GroundCache) are keyed by person, not body.

## Per-frame allocations: none in the new code
- Present:
  - KiteFlyActs is built only when the activity count changes.
  - FNames are function statics.
  - The head target is found by bone index, without a socket search.
  - The talk turn is arithmetic only.
  - HoldStay is a store.
- SetComputerClip builds an FString only when a pooled body is handed on, not per frame.
- LyudPets and LyudHandOff only do pointer lookups and compares.

## LOW - PeopleLife.cpp:2855 (RefreshSkyShow): people looked at the aurora to true north, the oval is drawn round magnetic north: FIXED
- What a player sees: at the northern lights, heads and pointing arms aim 16 degrees west of where the oval brightens.
- Cause: `BearingDirection(0.0)`, while ALyudRareSky draws the oval round `LyudRareSky::FSite().PoleBearingDeg` (344).
- FIXED:
  - The direction now uses `BearingDirection(LyudRareSky::FSite().PoleBearingDeg)`.
  - Added `#include "Sky/RareSkyModel.h"`. It is plain C++ in a namespace with #pragma once, and Private headers are on the
    module path (LyudReading.cpp includes "People/PeopleSim.h").

## MED - PeopleLife.cpp:3597-3620 (ANpcBody::HandsFull): a hand-off into hands a feature holds: FIXED
- What a player sees: a kite flyer, somebody leading a bike, or a restaurant guest resting on the table or holding the card
  is given or gives a thing through ULyudHandOff. The item is put on a palm that the feature's IK keeps on the bars, line or
  card, and the reach can't move it, so the thing rides there.
- Cause: HandsFull counted the manner's props, the book/spoon and the leash, but not ULyudBodyAnimInstance::HandsPosed (the
  SetBikeRider hand weights). Drive already respects HandsPosed for the pose prop (round 4).
- FIXED: HandsFull returns true while HandsPosed(), so the hand-off waits as for a busy hand and gives up after WaitFor. The
  header doc was updated.

## LOW - PeopleLife.cpp:~4136 (Drive): the hold-off release's `if (!bLookGiven) ClearLookCandidate()`: NOT FIXED (harmless)
- bLookGiven is now sticky after a body's first LookAtPoint, because nothing calls LookAtNothing any more (life4 noted
  this). So the clear runs only for bodies never given a look.
- Effect either way: at most one anim update with a "nothing" candidate after getting up, or one frame of a direct
  SetLookCandidate wiped. Nobody could see either, so I left it rather than churn the code.

## LOW - Sit pose: no SitTalk without a turn: NOT FIXED (for the callers' owners)
- Since round 1, seated bodies play SitTalk only with turn 1 (SetTalkTurn, or Chatter).
- The life's own pairs get turns, and the train and cable-car riders and the friends' host get SitTalk through Chatter.
- Other features that Drive a seated pair talking with no Chatter (LyudStationHall's seated pairs, if any) now sit idle.
- Suggested fix, for the hall's owner: call `Body->SetTalkTurn(...)` before Drive (any 0/1 alternation per pair), or
  Chatter on the line.

## LOW - Present booth-owner hold: 600 s cap: NOT FIXED (edge)
- If the shop screen stays open at the window for over 10 minutes past his hour, StayFor runs out. The sim then makes him
  leave, SetAway(true) hides him at the window, and the life's body stands up from the chair.
- Not worth a change: the hold is re-given every frame he is up, so this only happens with the shop held open more than
  10 minutes after his hour.

## Files edited
- Private/People/PeopleLife.cpp (aurora bearing + include; HandsFull honours HandsPosed)
- Public/People/PeopleLife.h (HandsFull doc)
