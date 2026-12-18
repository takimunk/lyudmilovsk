# fix8: round 8 (after b480d551): walrus fidgets off, band sway in step, restaurant dev toggle

Paths under unreal/Lyudmilovsk/Source/Lyudmilovsk. Nothing compiled (no Unreal); every edit re-read. tools/check_unity_names.py:
0 duplicated, 0 shadowed. No cloud suite builds BodyGestures (tools/mannersim, tools/peoplesim don't include it). Not committed.

## 1. LOW: walrus swimmers fidget with collar/sleeve/watch in trunks (rev7-fidget #4). FIXED.
- Seen: a swimmer shoulder-deep in the ice hole (EPersonPose::Walrus, StandIdle, PeopleLife.cpp ~4366) tugs a collar he
  doesn't wear, checks a watch, or brings a hand out of the water to the face.
- Fix: `ULyudBodyAnimInstance::SetFidgetsOff(bool)` (LyudBodyAnim.h ~238) + member `bFidgetsOff`; UpdateFidget's bFidgetFree
  tests `!bFidgetsOff` (LyudBodyAnim.cpp ~1470; a playing fidget eases out like any block); ResetForNewPerson clears it.
  ANpcBody::Drive (PeopleLife.cpp ~4175) sets it every frame to `Pose == EPersonPose::Walrus` (any Transit: in trunks going in
  and out too), so every other pose clears it. No other undressed/water pose exists: EPersonPose has no swim/sauna/banya
  (Hidden..Skate, Walrus); skaters left as they are (dressed, per rev7-fidget).

## 2. LOW: band musicians nod in step but sway in mirror (rev7-life #4). FIXED.
- Cause: KeepTime's SpineRoll/HeadRoll run on Sin(Beat*0.5) (period 4pi), but the band phase reached the body as Seed%628
  hundredths (mod 2pi): two musicians could differ by exactly 2pi, same nod, opposite sway.
- Fix: KeepTime takes its beat phase over 4pi: `KeepPh = (Body.Seed % 1257u) * 0.01f` (BodyGestures.cpp ~581; Rest still uses
  the shared Ph, so rests stay per person). PeopleLife Present (~1493) now tells fmod(Start*10.47 + BandPh, 4pi) with BandPh
  from %1257, and DriveManner (~3214) clamps the seed to 0..1256 (4pi*100 = 1256.6). Non-band keep_time bodies keep their
  own random phase (now over 4pi). SetMannerBeat's doc (PeopleLife.h:616) says 0..4pi.

## 3. LOW (dev-only): `lyud.Restaurant 0` while a guest is posed leaves the hands posed (fix7-rest note). FIXED.
- Fix: LyudRestaurant.cpp Tick early return (~2079): if bNear was on, set it off and ReleaseGuestHands on every prop, once
  (later frames see bNear false and return at once; turning the cvar back on recomputes bNear normally). Applies the same
  way for !bLayout (Props empty then).

## Files edited
- Private/People/LyudBodyAnim.cpp, Public/People/LyudBodyAnim.h, Private/People/PeopleLife.cpp, Public/People/PeopleLife.h,
  Private/People/BodyGestures.cpp, Private/Restaurant/LyudRestaurant.cpp
