# rev7-fidget: round 7, a review of round 6's idle fidgets (2026-12-12)

Owned: LyudBodyAnim.{h,cpp}, BodyGestures.{h,cpp}, LyudHandOff.{h,cpp}. Reviewed: `git diff 18d7c9c6 HEAD` of those files,
plus the lead's ANpcBody::SetFidgetPersona forwarder (PeopleLife.cpp:3437, .h:620) and its call (PeopleLife.cpp:1464), read only.
Edited: Private/People/LyudBodyAnim.cpp and Public/People/LyudBodyAnim.h. BodyGestures and LyudHandOff are unchanged.
tools/check_unity_names.py reports 0 duplicated and 0 shadowed names. Nothing was committed.

## 1. MED: an NPC handing a thing to the hero can fidget with it in the hand (var6's risk is real). FIXED.
- **What the player sees.** In LyudHandOff's NpcGives, the thing is attached to the NPC's hand socket. ANpcBody::ReachToward
  holds the arm out for NpcHoldOut (2.8 s from Phase 1). Phase 2 then keeps the thing on the hand until the hero's fingers
  close on it, or for up to 3 s after the 0.7 s NpcHandOut, so up to about 0.9 s after the reach is down. ReachToward also
  does nothing past 260 cm or on a hidden body, and DriveManner drops the reach while the person is in Transit. In each of
  those gaps the body is on a bare StandIdle or SitIdle, with no gesture and no HandsPosed, so a TouchFace, Collar or
  HandsFront fidget could carry the diary or the bottle to the chin. The same can happen for the 0.25 s a manner's prop
  takes to shrink away.
- **Fix.** LyudBodyAnim.cpp UpdateFidget gets a new last test, `!FidgetHandHolds()`. A fidget is blocked while any
  *visible* child of the mesh is on a hand socket (`hand_l`, `hand_r`, `middle_01_l` or `middle_01_r`). This catches
  LyudHandOff's props, MannerProp and PoseProp while they show, and any future feature that sockets a prop into a hand. It
  only walks the mesh's AttachChildren array and compares FNames, so it allocates nothing. It runs only after every
  cheaper test has passed. As with any other block, a fidget that is playing eases out, and the next one waits 4-10 s
  after the hand is free. LyudHandOff itself needed no change.

## 2. LOW-MED: a child's hands jump when a fidget or manner ends (gesture Scale pop). FIXED.
- **What the player sees.** UpdateGesture copied `GW.Scale` every frame. A fidget sets Scale to the child's body scale
  (about 0.6-0.8). Once it ends, or is cut off by a look or a talk, GW is the default pose, whose Scale is 1. The hands
  are still easing out at weight 0.2-0.8, and Apply multiplies their offsets by the scale, so a child's hand jumped
  outward by up to a third of its reach, about 2-6 cm, in one frame. A child's manner ending had the same pop before round 6.
- **Fix.** `GestureNow.Scale` takes `GW.Scale` only while `GW.IsActive()`. When nothing is wanted, the hands that are
  easing out keep the size they had.

## 3. LOW (compile safety): SetFidgetPersona parameter names. FIXED.
- The inline LyudBodyAnim.h `SetFidgetPersona(float Nerve, ..., uint32 Seed)` is now `(InNerve, InCuriosity, InTidy,
  bInLeftHanded, InSeed)`. I found no clash today, but `Seed` is a member of ANpcBody, and a later `Seed` or `Nerve` member
  on the anim instance would turn this into a -Wshadow error. The forwarder in PeopleLife already uses InSeed, and its
  other names do not clash with any ANpcBody member.

## 4. LOW: fidgets for walrus swimmers in the ice hole and for skaters. NOT FIXED (PeopleLife.cpp, lead).
- PeopleLife.cpp:4368 plays `StandIdle` for EPersonPose::Walrus, shoulder-deep in water, and :4353 plays it for a skater
  idling on the ice. Walrus swimmers can do Collar, Sleeve and Watch fidgets in swim trunks, or touch their face with a
  hand that comes up out of the water.
- Suggested fix: a small public `void SetFidgetsOff(bool bOff)` on ULyudBodyAnimInstance (my file; the lead or the next
  owner adds it and tests it in UpdateFidget's bFidgetFree), called by ANpcBody's Drive with `Pose == EPersonPose::Walrus`.
  Skaters are fine as they are.

## Checked and found right (no change)
- **Compile.**
  - The cvar is `static TAutoConsoleVariable<int32> CVarLyudFidgets`, with a unique prefix, read with GetValueOnGameThread.
  - All the members are initialised in the class body, and ResetForNewPerson resets the person-bound ones.
  - Every local in UpdateFidget has a `Fidget` prefix, and none matches a member (FidgetBody vs FidgetBodyScale is fine).
  - In BodyGestures, the EvalFidget, PickFidget and FidgetGap locals follow the names Eval already uses.
  - `using LyudGesture::EFidget` in function scope is fine.
  - `EFidget::Num` is used as an array bound through a cast, which is OK.
  - The const refs are right: `const FLyudGesturePose& GW = cond ? FidgetPose : GestureWant` binds to two lvalues of the
    same type, so there is no temporary.
- **Gating.** A fidget never plays with a manner (GestureWant active, which includes ANpcBody's ReachTo), HandsPosed,
  HoldInFist, a voice line, chatter, an explicit look, Attend, eyes shut, or a clip other than the three idle clips.
  Being blocked sets FidgetKind to 0, so GW goes back to GestureWant and every channel eases out through the same springs.
- **Blend into a manner that starts mid-fidget.**
  - When the anchors differ, the old hand's weight first eases to the clip at 8/s. Below 0.02 it is snapped to the new
    goal, at weight 0.
  - When the anchors match, the hand goes through BodyAnimFollow at HandPace.
  - The head, spine and jaw use the same springs as before.
  - The scale is the same on both sides: FidgetBodyScale has the same formula and clamp as ANpcBody::BodyScale
    (PeopleLife.cpp:3819).
  - Nothing pops.
- **Head-yaw sign.** HeadYaw is "+ toward the left" (LyudBodyAnim.h:45), and Apply turns by `-HeadYaw` (sign3).
  - The watch fidget turns `MainSide * 7` (to the right for a right-hander, whose left wrist is drawn across the chest
    to the right of centre). This matches the CheckWatch manner (BodyGestures.cpp:277).
  - The Glance side comes from the seed, so its sign has no meaning.
- **Kids.** PickFidget gives no weight to Watch, Collar, Sleeve or HandsBack when bChild is set. bChild means
  `FidgetBodyScale < 0.8`, the same threshold as PeopleLife.cpp:3964 (the FoldArms filter). On the very first frame of a
  new mesh, the scale is still 1 until the KidTempo block runs after UpdateGesture. That does no harm, because the first
  fidget is at least 2 s away.
- **Per-frame allocations.**
  - The FNames are static.
  - The lambdas capture by reference or `this` and are not std::function.
  - FidgetPose is a member.
  - EvalFidget assigns a POD.
  - No TArray or FString is built.
- **Determinism.**
  - Every draw is a hash of (seed, FidgetCount, salt), and the timing is on the body's own Clock.
  - With SetFidgetPersona, the seed is `P.Id * 2654435761 + 1`. Without it, the seed comes from GetUniqueID: that is
    stable within a session, though not across sessions.
  - A fidget that is cut off does not advance FidgetCount, so the same kind comes back next time. That is still
    deterministic.
