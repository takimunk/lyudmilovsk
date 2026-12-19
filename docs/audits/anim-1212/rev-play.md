# rev-play: round-5 review of kite, booth owner, dinghy/launch, bikes, yard games, train conductor

Scope: `git diff 47f5758f HEAD` for these files, which I own: Private/Kite/LyudKite.cpp, Public/Kite/LyudKite.h,
Private/Sailing/{LyudDinghyBuild.cpp, LyudDinghyCrew.cpp, LyudDinghyImpl.h, LyudSailLaunch.cpp}, Private/BoothOwner.cpp,
Public/BoothOwner.h, Private/Bikes/LyudBikeSubsystem.cpp, Private/People/LyudYardGames.cpp, Private/Railway/LyudTrainPassenger.cpp.
Paths are under unreal/Lyudmilovsk/Source/Lyudmilovsk. Nothing could be compiled here (no Unreal). I went through each
API call by hand, and tools/check_unity_names.py is clean (0 duplicated, 0 shadowed).

## Compile / API check (no errors found)
- FBikeRiderPose / FHand fields (Weight, Grip, Axis, Radius, PalmNormal, FingerDir, Close, PelvisWeight, TorsoPitch,
  bAutoLean, HeadUp, Feet[].Weight): these match Public/Bikes/LyudBikeRider.h. `ULyudBodyAnimInstance::SetBikeRider(const&)`
  and `PlayClip(Seq, bLoop, Rate, Blend, StartTime)` match LyudBodyAnim.h:181/214.
- `ANpcBody::Mesh` is a public TObjectPtr. `GetBodyScale() const`, `LookAtPoint(const FVector&, float)`,
  `SetManner(uint8, uint8, float, float, bool, UStaticMesh*, UStaticMesh*)`, `Drive(...)` and `DriveBike(...)` all match
  PeopleLife.h. `UPeopleLifeSubsystem::GetShownBody(int32) const` returns AActor*, and every call casts it.
- `LyudMotion::Damp<float>(Cur, Target, Vel&, SmoothTime, Dt)` and `LyudMotion::Smooth()` are used correctly, and
  `lyud.Anim.Smooth 0` snaps (Vel zeroed). `GetSafeNormal/GetSafeNormal2D(Tol, ResultIfZero)` is valid UE5.
- `ULyudInventoryUI::Get(const UObject*)` and `IsOpen() const` are fine on the const pointer in BoothOwner.
  `FCString::Strcmp` on TCHAR is fine. `GetTypeHash(FName)` is fine (C.Key and DriverKey are FName; the fleet gives each
  person their own key).
- Bike OnFoot lambda: it uses only P, Body and DeltaTime, and no outer local is declared before it under the same names,
  so -Wshadow is fine. `DriveBike(nullptr)` returns before its new `Clock += DeltaTime`, so a body on foot isn't
  clocked twice.
- Per-frame cost: the jib sheet is two UStaticMeshComponents moved with SetRelativeLocationAndRotation and
  SetRelativeScale3D, like the mainsheet. There is no mesh rebuild, no allocation and no MarkRenderStateDirty, and both
  setters early-out when nothing changed. The kite arm poses are stack structs. The new ArmsDown array is a member, and it
  grows only when a flyer leaves.

## Defects

### MED - Private/BoothOwner.cpp Tick / SetAway, Public/BoothOwner.h SetHourOver: the owner could stop coming to the window for good. FIXED
- What the player sees: after the people's life is stopped while the owner is up with his hour over (dev toggle, reload),
  he never comes to the window again.
- Cause: life3 (round 3) made the life set `SetHourOver` every frame. The only things that cleared it were the next
  SetHourOver and `SetAway`. `UPeopleLifeSubsystem::Stop` calls only `SetAway(false)`, which is a no-op when he is already
  there, so bHourOver stayed true. A smaller slip: `SetAway(false)` on his arrival frame wiped the SetHourOver the life had
  given a moment earlier in the same Present.
- FIXED: the hour now goes stale. SetHourOver stamps HourToldAgo and HourUntoldTicks. If neither is renewed for over 1 s
  and over 3 ticks, the hour is not over (both conditions, so a one-frame hitch does not count). SetAway clears the hour
  only when he goes away, not when he comes in.

### LOW - Private/BoothOwner.cpp Enter(SittingDown) and the StandingUp end: a pop of up to 30 cm when his hour ended as he stood up. FIXED
- What the player sees: his hour ends during StandUp. At the end of the clip he is sent straight back (ToWindow, then
  ToSeat, then SittingDown, all in the same frames). The new sit-down slide started from `Pos` and threw away the
  0.5 s stand-up slide that was still running, so he jumped ~30 cm.
- FIXED: both StartSlide callers now start from where he is shown (`Pos + SlideNow()`).

### LOW - Private/BoothOwner.cpp Play: a sync LoadObject and a string format at every start and stop of his steps. FIXED
- Cause: round 3 added walk-in-place handling (bStepping), so Play now runs at each step start and stop as well as at
  each state change. Each call did `LoadObject` plus `FString::Printf` for the shared clip.
- FIXED: the clips are looked up once each and kept in `UPROPERTY(Transient) TMap<FName, TObjectPtr<UAnimSequence>>
  SharedClipCache`.
- Checked the contradiction between rounds: BoothOwner's own slide and stepping logic against life3's hold logic. With
  the fixes above they agree:
  - The life holds the sim while IsUp.
  - The hour turns him back from ToWindow or AtWindow, unless the shop screen is open with the hero there.
  - He sits down and IsUp goes false.
  - The hold is let go, and SetAway(true) hides him seated.
  - There is no stuck state. The longest wait is the 600 s hold while the hero keeps the shop open.

### LOW - Private/Kite/LyudKite.cpp TickTown, removal of a town flight: the flyer's arms dropped in one frame. FIXED
- What the player sees: when a townsperson finishes flying (their activity ends), their arms snap from out on the line
  to the walk clip in one frame.
- FIXED: the flyer's arm weight, the kite's last place and the steer go into a small member list
  (`ULyudKiteFlying::ArmsDown`, LyudKite.h). Each frame the arms ease down with LyudMotion::Damp (0.25 s; they snap with
  `lyud.Anim.Smooth 0`) and are let go at 0. An entry is dropped as soon as one of these happens:
  - the body leaves view (the pool clears the pose);
  - the person becomes the hero's kite helper;
  - the person starts flying again.

### LOW - Private/Sailing/LyudDinghyBuild.cpp ApplyLod: the jib sheet pieces flashed on boats that are not cadets. FIXED
- What the player sees: an optimist or luch coming into Near shows a metre of rope standing at the hull's origin for one
  frame. The same happens on a cadet without crew, for its jib tail.
- Cause: ApplyLod showed all four Rope pieces on Near. Only the next MoveParts hid Rope[2] and Rope[3] again.
- FIXED: Rope[2] is shown only on the cadet. Rope[3] is left to MoveParts, which shows it only while a crew's hands are on
  it.

### LOW - Private/Sailing/LyudDinghyBuild.cpp MoveParts / LyudDinghyCrew.cpp CrewHands: the jib tail hand closed on air. FIXED
- What the player sees: the cadet crew's right (tail) fist on the port deck is clenched with no rope in it, because the
  sheet ended in the forward fist.
- Fix:
  - I checked the cadet numbers: the lee fairlead, the forward grip and the tail grip (sail_grips.json
    Sail_Crew_Jib_Port, ClipScale 0.86) lie on one line. The forward grip is 1.5 cm off the line from the lead to the
    tail.
  - FIXED: the sheet's second piece now runs from the lead through the forward fist to the tail fist. CrewHands uses the
    same line (lead to tail) as both hands' rope axis.

### LOW - Private/Sailing/LyudDinghyCrew.cpp CrewTick: a random loop phase right after a tack. FIXED
- What the player sees: after a tack, the crew blends from the end of the crossing clip to a random point of the seated
  loop.
- Cause: round 4's own-phase change (bOwnPhase) applied to every fresh seated loop, including the one right after a
  crossing. The tack clips are made to end as the new side's loop starts (sail_clips_boat.py: "ends as Sail_Helm_Stbd",
  and Crew_Tack "sits on the new side and takes the new sheet").
- FIXED: no own phase straight out of a Cross. This loses no variety: each boat tacks on its own time, so the fleet is
  out of step already.

## Checked, not a defect
- Kite KiteFlyerArms / KiteHelperArms math:
  - Body frame: the mesh faces +Y, and Right = Up x Fwd is the body's right in UE.
  - The one-line fist is the right hand.
  - The palms face inward, and the fingers are at right angles to the line.
  - The helper's grips are ±18 cm across the sail, 8 cm under the bridle point.
  - Reach: the hold point is 28 cm out and 195 cm up times the body scale, and an adult's hands reach it about 50 cm
    from the shoulder.
- The helper hand-over: TickTown runs before TickHelperArms in the same Tick, and a flight with `F.Person == HelperArms`
  skips its own pose. The helper's arms ease from the flyer's ArmW. Swapping helpers lets go of the last helper's arms
  at once. A pooled body resets HelperArms.
- Kite tree look: LookIn cycles every 6 s, with a LookAtPoint each frame for 3 of them. It doesn't fight the flyer look,
  because bLineOut is false while the kite is caught.
- The dinghy jib clew: Def.Jib + FQuat(JibAxis, -O.Jib) applied to (-100, 0, 14) matches the drawn Jib, whose foot ends at
  (-100, 0, 14) (Build: BothSides). The Lee side matches the clew's side.
- The yard rope-turner lean (`M == 1 ? -2 : 2`), the yard walk-back pace and time, the conductor's look at the hero, and
  the bike OnFoot path (which only runs for people with BikeMode > 0 or a bike act) are all fine.
- Left as is, very small: KiteFlyerArms looks up the "head" bone by name twice per flyer per frame. There
  are only a few flyers, so I left it.

## Files edited (round 5)
- Private/BoothOwner.cpp, Public/BoothOwner.h
- Private/Kite/LyudKite.cpp, Public/Kite/LyudKite.h
- Private/Sailing/LyudDinghyBuild.cpp, Private/Sailing/LyudDinghyCrew.cpp
