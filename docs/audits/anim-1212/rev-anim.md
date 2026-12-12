# rev-anim: round-5 review of LyudBodyAnim.cpp / LyudBodyAnim.h (`git diff 47f5758f HEAD`)

Owned: Private/People/LyudBodyAnim.cpp, Public/People/LyudBodyAnim.h. Read as the compiler and as a skeptical reviewer
across the four rounds of edits layered on these files.

## Fixed

1. **LOW (more4.md note), LyudBodyAnim.cpp UpdateGesture (~:1436-1453), LyudBodyAnim.h FLyudGesturePose. FIXED.**
   - What a player sees: a snowball thrower's whip comes through late and short. The hand goal moves Back->Release (~45 cm)
     in ~0.18 s (peak ~370 cm/s), but UpdateGesture capped every gesture hand at 180 cm/s.
   - Fix:
     - New field `FLyudGesturePose::HandPace` (cm/s, default 180, so every existing pose is unchanged, including
       LyudYardGames' poses and `G = FLyudGesturePose()` in BodyGestures::Eval).
     - UpdateGesture follows the goal at `clamp(GestureWant.HandPace, 60, 600)`. The fingers' and palm's turn rate
       scales by the same share (12 rad/s x pace/180).
   - **NEEDS rev-gest (BodyGestures.cpp owner): set `G.HandPace = 450.f;` in `case EManner::Throw:` (BodyGestures.cpp
     ~:616-641).** I didn't edit their file. Until they do, the throw behaves as before. Their comment there ("the body's
     hand pace (LyudBodyAnim, 180 cm/s) crosses each in ~0.25 s") should then say 450 / ~0.1 s.
2. **LOW (compile safety), LyudBodyAnim.h: `TWeakObjectPtr<const USkeletalMesh> TempoMesh` (round 2) with no
   declaration of USkeletalMesh in the header.** It only compiled if an engine header happened to declare it. FIXED:
   `class USkeletalMesh;` forward declaration added.

## Checked, no change needed
- API/types:
  - `CS.SafeSetCSBoneTransforms(TConstArrayView<FBoneTransform>(&X, 1))` is the same form as in BirdAnimInstance and
    AnimalAnimInstance.
  - `FBoneTransform(FCompactPoseBoneIndex, FTransform)`, `FQuat(FVector axis, rad)` and `MakeCompactPoseIndex(FMeshPoseBoneIndex(..))`
    are correct.
  - `LyudMotion::Damp<T>(Cur, Target, Vel&, SmoothTime, Dt)` matches Public/LyudMotion.h for float and FVector.
  - `FVector::GetSafeNormal(Tol, ResultIfZero)`, `FQuat::Slerp` with a float alpha, and `EAllowShrinking::No` are fine.
  - `ShownRate` is const and only reads.
  - Every new member has an initializer.
  - No `-Wshadow`: the new locals (Far, Rest, ChestWant, HeadYawWant, Twist/Twisted, YawSoFar, Side, Stale, RateP,
    TempoAsset, Hips*, PlayWorld, bStale, bAgain, bGoing, PcRate, Tc, HandPace, TurnPace) clash with no member or
    outer local.
  - tools/check_unity_names.py reports 0 issues.
- Thread safety:
  - Proxy fields (Cur, Alpha, bTakeOffset, TakeWait, ChestYaw, Gesture, rates) are written on the game thread only through
    GetProxyOnGameThread, which waits for the worker.
  - TakeWait, bOffset, LastClip and PoseFor are written only on the worker (Update, then Evaluate).
- Contradictions between rounds:
  - Tempo jitter vs AskedRate: consistent. PlayClip and SetClipRate store AskedRate, and NativeUpdate reapplies
    ShownRate(AskedRate) after UpdateBody's Vel. A walk that starts below 20 cm/s plays ±7% off for ~0.1 s, then
    comes to its speed's rate. That is a rate change, not a time jump.
  - One-offs (PC_Stretch, sitting down) are never jittered, so the PcUntil `/ PcRate` fix holds.
  - TakeWait vs the 0.6 s stale check: they don't conflict. They cover different cases: TakeWait covers bodies updated
    but not drawn (AlwaysTickPose crews), and the stale check covers bodies not updated (OnlyTickPoseWhenRendered). Both
    just drop the pending blend.
  - Head-yaw sign: neck and head turn by -HeadYaw, the chest by -ChestYaw. +Z by +a takes +Y toward -X, and the look's
    yaw atan2(D.X, D.Y) is toward +X (left). This agrees with the eyes' EyeWant (same left-positive Want.X) and with
    BodyGestures::Apply (sign3 #3).
  - The nod axis `Side` is perpendicular to the turned face (checked).
  - The PlayClip "again" rule (a played-out one-off, or BlendTime 0, restarts): all callers (ANpcBody::Play guarded by
    `Playing != Name`, BoothOwner, DinghyCrew, SailLaunch, UpdateComputer) call it on change, not every frame. Nothing
    restarts a one-off each frame.
- Per-frame allocations:
  - LastClip and Offset use SetNumUninitialized with no shrink (they grow once).
  - KidTempo's ref-skeleton walk runs once per mesh asset.
  - The twist's SafeSet runs only while |ChestYaw| > 0.05.
  - Nothing new allocates.

## Not fixed (noted)
3. **LOW, LyudBodyAnim.cpp UpdateLook (~:1516) `bWide` needs `bAttending && Clock < AttendUntil`.**
   - When an explicit Attend expires while the target is 70-125 deg round, the toggle (only inside the in-range branch)
     doesn't run. bAttending stays true, and the next time the target comes within 70 deg the first toggle turns
     attention *off* for 3-8 s.
   - This is by design for brief goodbyes. It's minor and was left as it is.
4. **LOW, LyudBodyAnim.cpp Procedural (~:670-680 and the head loop), plain SetComponentSpaceTransform on cached bones.**
   - The breathing and the motion lean don't fully propagate. With desk IK (Turn(head) caches the head), the neck's 0.35
     look share doesn't reach the head.
   - This is already sign3 #5, deferred on purpose: the amounts were tuned by eye with this behaviour, so changing it
     needs a look on the Mac.
