# sign3 - round 3: the head-yaw sign, checked from scratch (2026-12-12)

Owned: Private/People/LyudBodyAnim.cpp, Public/People/LyudBodyAnim.h, Private/People/BodyGestures.{h,cpp},
docs/town_manners.md. Edited: LyudBodyAnim.cpp, BodyGestures.cpp, docs/town_manners.md. Nothing was compiled; nothing
was committed.

## Verdict: KEEP round 2's `-HeadYaw` in LyudBodyAnim.cpp Procedural (high confidence)

I didn't rely on anim2's argument. The proof has five parts, and every one comes from this code base or from plain
quaternion algebra:

1. **The mesh faces +Y in component space.**
   - Townsfolk: PeopleLife.cpp:4005 sets the mesh yaw to `Facing - 90`, so the mesh's +Y goes along the actor's
     Facing.
   - The hero does the same: HeroCharacter.cpp:90 sets the mesh's relative rotation to `FRotator(0,-90,0)`.
   - The rig: blender/humans/standin_rig.py:8 says "Blender character space: faces -Y, its left is +X". The
     glTF/FBX import flips Y (MakeEyes notes "y flipped into UE"), so in UE the face is at +Y and the left stays at +X.
   - Check on the left: in UE's Z-up frame, turning right takes X to Y and Y to -X. So for a body facing +Y, the right
     is -X and the left is +X. The yaw −90 mapping agrees: mesh +X becomes actor −Y, which is the actor's left.
2. **HeadYaw is measured toward +X.** UpdateLook (LyudBodyAnim.cpp:~1517) puts the target into component space with
   `C.InverseTransformVectorNoScale` and takes `Yaw = atan2(D.X, D.Y)`. A target at +X gives a positive yaw.
   SetLookCandidate stores the world point unchanged. The eyes follow the same convention: the gaze vector is
   `(sin E.X, cos E.X, ...)`, so a positive Eye.X looks toward +X. `EyeWant = Want - Chest - Head` assumes the head has
   already turned toward +X by Head.X.
3. **The turn is in component space.** `T.SetRotation(Q * T.GetRotation())` on the CS transform: UE's `A*B` applies B
   first, so Q acts about the component's own axes.
4. **The algebra.** `FQuat(+Z, a)` is the standard right-handed formula. It takes (0,1,0) to (-sin a, cos a, 0), so a
   positive angle takes the face toward -X. Turning by `-Yaw` takes +Y to (sin Yaw, cos Yaw), which is exactly the
   direction of D. Only point 1 matters for this. Labelling which side is "left" doesn't change it. If the face were -Y
   instead, a target in front would read 180 deg, fail the 70-deg test, and nobody would ever look at anything.
5. **An independent check in shipped code.** The hero's look (HeroAnimInstance.cpp:337-363) turns by `+LookYaw` about
   +Z, and its comment says "look-right is +Z yaw". LookYaw is `Control.Yaw - BodyYaw` (HeroCharacter.cpp:460), and a
   positive yaw in UE turns to the right. The player sees the hero's look all the time, so a flip there would have
   been noticed. +Z = right agrees with point 4.

The pitch was right from the start: about +X, a positive angle takes +Y to +Z, so a positive HeadPitch lifts the face.

**Git history** (fetched to depth 400, 3161 commits). The look came in with 893859ade ("natural bodies and living
faces") as `FQuat(UpVector, +HeadYaw)` together with `atan2(D.X, D.Y)`. It stayed that way until 9c06055d. I found no
commit, shot or doc that says the townsfolk's looks were checked and found correct. Before round 2 their heads turned
away from the player and the eyes turned further the other way.

## Findings

1. **HIGH, LyudBodyAnim.cpp:681-717, the look's head yaw sign. KEPT as round 2 left it (`-HeadYaw`, `-ChestYaw`).**
   Verified as above.

2. **HIGH, LyudBodyAnim.cpp:684-702, round 2's back twist mostly did nothing. FIXED.**
   - Seen: an over-the-shoulder look (a goodbye, an answer to a wave behind) reaches only about 88 deg instead of 125.
     The chest turns about 16 deg, the shoulders and arms don't follow it, and the nod tilts sideways at the end.
   - Cause: `FCSPose::SetComponentSpaceTransform` does not invalidate cached children. Before this point, ClipHand
     (:607) has already cached spine_01..03, the clavicles and the arms, and the breathing has cached the neck. So:
     - `Turn(spine_01)` doesn't reach spine_02/03, and spine_02 is turned back against it when the pose goes local;
     - spine_03 ends at only its own 0.35 share;
     - the neck, the head and the arms get none of the twist;
     - YawSoFar assumes they did, so the nod's axis is off by up to 45 deg.
     The file already handles this for the fingertip (:664, "set safely").
   - Fix: the three twist turns now use `CS.SafeSetCSBoneTransforms` (the same `TConstArrayView<FBoneTransform>(&X, 1)`
     form as :664). That converts the cached children to local, so the chest gets the whole ChestYaw, and the neck,
     the head and the arms follow it. It runs only while ChestYaw > 0.05.
   - Side effect: during such a look, a desk-IK hand also follows the twist. A seated desk worker answering a goodbye
     behind them is rare.

3. **MED, BodyGestures.cpp:637-639 (now :640-645), LyudGesture::Apply had yaw and roll the wrong way round. FIXED.**
   - FLyudGesturePose (LyudBodyAnim.h:45-46) defines HeadYaw, HeadRoll and SpineRoll as "toward the left". By point 4,
     +Z takes the face right and +Y takes the top left. Apply turned by `+HeadYaw` and `-Roll`, so both came out
     mirrored.
   - What players saw:
     - **the head turned away from a sky show** (round 2's ShowLeft in LookSky, PointSky and Photo; at PointSky the
       head went one way and the pointing arm the other);
     - the torch's look swung away from the beam's hand;
     - CheckWatch looked to the side away from the watch;
     - the mop's back roll leaned against its own comment ("toward the main hand's side").
   - Fix: Apply now turns by `-HeadYaw` about Z, `+HeadRoll` and `+SpineRoll` about Y. A comment there sets out the
     convention.
   - Call sites whose drawn look was already natural keep it, with the sign changed at the site:
     - ScratchHead `HeadRoll = MainSide*5` (into the scratching hand);
     - PhoneCall `MainSide*4` (toward the phone);
     - SkipStone `SpineRoll = MainSide*7` (the throwing shoulder down).
   - CarryBag (`-MainSide*2`) now leans away from the bag, against its weight, which is what its sign meant.
   - The symmetric ones are unchanged in effect: Sway, KeepTime, Doze, Paint, LookSky's wander, Binoculars,
     Newspaper.

4. **LOW, LyudYardGames.cpp:125 (not mine), the rope turner's `G.SpineRoll = -2.f * E`.** NOT FIXED.
   - With Apply fixed, this now shows as a 2-deg lean to the right (it was to the left), whichever hand turns the rope.
   - Suggested fix (yard games owner): `-MainSide`-style, `(bLeftHanded ? 2.f : -2.f)` if the lean is meant toward
     the turning hand. Otherwise leave it: 2 deg.
   - Lines :145 and :186 are symmetric sines and don't care about the sign.

5. **LOW, LyudBodyAnim.cpp:670-680, the breathing and the motion lean are set on cached bones. NOT FIXED.**
   - The lean on spine_01 (`-LeanPitch*0.6`) doesn't reach spine_02/03 and is turned back above them, so only the
     spine_01 segment tilts.
   - The breathing's clavicle lift doesn't reach the cached arms.
   - With DeskLean, `Turn(head)` caches the head, so the look's neck share doesn't reach the head (the head turns 0.65
     of HeadYaw, not 1.0).
   - Not fixed: these lean and breathing amounts were tuned by eye on the Mac with this behaviour. Making them
     propagate would change every walker's lean. Put them through SafeSet (as in finding 2) only together with a look
     at a start, a stop and a turn on the Mac.

6. **Round-2 diff review of my files (compile and logic).**
   - BodyAnimFollow and BodyAnimTurnDir: signatures, `UE_SMALL_NUMBER` and FQuat::Slerp usage match. The anonymous
     namespace names are unity-safe.
   - The new members (Chest, ChestVel, KidTempo, TempoMesh, AskedRate, GestureOffVel, GestureHeadVel, bLookExplicit)
     have no shadowing locals.
   - KeepTime and Serve in BodyGestures: the locals Rest, Held, Under, Out and Hand sit in their own case braces.
   - The ClipFor sail static_assert (`SailCheer + 1 - SailRig`) is right.
   - Nothing else found.

7. **docs/town_manners.md: keep_time and serve added to the Manners section. DONE.** It covers the rows from
   manners.json:101/104/118, their timings, and that both count as busy in Passing.

## How to verify on the Mac

Build first, then check each of the following.

1. **The eyes (unchanged, the reference).** In PIE, open the console and run `lyud.Face.EyeFix 1` and
   `lyud.Face.EyeYaw 30`. Every drawn person's irises go to **their own left**, which is your right when you face
   them. Then `lyud.Face.EyeFix 0`.
2. **The look.**
   - Run `lyud.Face.Log 1`.
   - Stand 3-5 m in front of an idle townsperson, then step sideways until you are about 40 deg to their left (your
     right as you face them).
   - The log line `head (X, Y)` should read a positive X.
   - The person's head and eyes should both come **toward the camera**, the eyes a little ahead of the head, then
     drift off after 2-6 s.
   - Repeat from their right: you should see a negative X and the head turned to you.
   - If the head goes away while the log shows the right sign, the `-HeadYaw` is wrong. Revert both this and
     finding 3, but nothing should point that way.
3. **A wide look (finding 2).** Walk past a friend pair or a waver so that a goodbye is called (Passing:
   ANpcBody::LookAtPoint) when you are behind one of them. Their chest, shoulders and arms twist round, and the head
   ends over the shoulder facing you. No shoulder should stay square while the chest skin twists, and the nod
   shouldn't tilt sideways.
4. **Gestures (finding 3).**
   - `lyud.People.Manner torch` at night (or in a dark interior): the head follows the side the torch hand swings to.
   - `lyud.People.Manner check_watch`: a slight look toward the main-hand side, where the watch sits across the chest.
   - `lyud.People.Manner phone_call`: the head tilts toward the phone ear, as before.
   - `lyud.People.Manner scratch_head`: the head tilts into the hand, as before.
   - `lyud.People.Manner carry_bag`: a slight lean away from the bag.
   - Sky show (a fireworks or aurora evening with look_sky, point_sky or photo): the head is turned toward the show,
     the same way as the pointing arm.
   - `lyud.People.Manner auto` when done.
5. **Smooth off.** Run `lyud.Anim.Smooth 0` and repeat check 2. The head still turns toward you (the sign doesn't
   depend on the springs).
