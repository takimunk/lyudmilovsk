# anim2: round 2 findings (LyudBodyAnim)

Owned: Private/People/LyudBodyAnim.cpp, Public/People/LyudBodyAnim.h. Not compiled (cloud); tools/check_unity_names.py
passes (0 duplicated, 0 shadowed). Line numbers are after my edits.

## Round-1 diff review (fefafe47)

Compile check: every new member is declared (TakeWait, LastUpdateWorld, MouthPhase, RateJitter, ShownRate; BreathPhase
existed), ShownRate is const and reads only members, no new local shadows a member (bGoing, bStale, bAgain, PlayWorld,
BodyWorld, NowWorld, Stale, PcRate, At moved up, not doubled), GetTimeSeconds() is double against a double member. No
compile errors found. Logic: PlayClip's "again" restart only fires for a played-out one-off (or BlendTime 0), and every
caller (ANpcBody::Play behind `Playing != Name`, BoothOwner, dinghy, sail launch) calls on a change, not every frame, so no
one-off is pinned at its start. Two slips, fixed:

1. MED, LyudBodyAnim.cpp:345 FLyudBodyAnimProxy::Update (TakeWait). FIXED.
   - Seen: a person in view during one long frame (a hitch of 0.3 s+, a level streaming in) changed clip with a pop.
   - Cause: TakeWait was added before the test, so the update before the first evaluation (always there: update, then
     evaluate) already counted; one frame over max(BlendTime, 0.25) cancelled the blend of a body that is on screen.
   - Fix: test first, then add: the first update never counts; only a body updated without being drawn times out.
2. LOW, LyudBodyAnim.cpp:767 ShownRate / :1036 NativeUpdateAnimation. FIXED.
   - Seen: someone who sets off walking with a clip started while still (Vel < 20 cm/s at PlayClip: the booth owner's
     walk, anyone whose caller sets the rate once) kept the idle tempo jitter (x0.93-1.07) on the walk for good: the
     feet slid up to 7%.
   - Fix: the asked rate is kept (AskedRate) and ShownRate applied again each update, so the tempo follows whether the
     body is on the move now.

## Task fixes

3. HIGH, LyudBodyAnim.cpp:1406 UpdateGesture (gestures.md). FIXED.
   - Seen: claps whose hands never met, waves at a third of their swing, rubbing hands / head-scratch invisible, nods at
     ~0.6.
   - Cause: the goal itself low-passed (Dt*7, tau ~0.14 s; head angles Dt*5).
   - Fix: the hand goal follows a stiff critically damped spring (LyudMotion::Damp, SmoothTime 0.04 s: ~0.9 of a
     2-3 Hz clap/wave comes through) whose speed is held under 180 cm/s (a clap peaks ~75, a wave ~80; a 30 cm jump of
     the goal under a hand is crossed in ~0.2 s with a soft start and stop). Fingers/palm turn by slerp, most of the way
     each 1/20 s and at most 12 rad/s; curl Dt*14. Head pitch/yaw/roll: spring 0.06 s, max 150 deg/s (the 2 Hz nod
     nearly whole; a head let go comes back in ~0.2 s). Spine angles and weights keep the old ease (start/stop of a
     gesture unchanged). Spring velocities reset when a goal is taken afresh, on an anchor change and in
     ResetForNewPerson. lyud.Anim.Smooth 0: the speed limit alone (no spring), still no arm thrown across.
     Helpers: BodyAnimFollow (FVector, float), BodyAnimTurnDir (anonymous namespace, unity-safe names).
4. HIGH (new), LyudBodyAnim.cpp:681-711 Procedural: the look turned the head AWAY from what it looks at. FIXED.
   - Seen: everybody who looks at the player (or a friend, a speaker at a listener) turns the head the other way, the
     eyes rolled the other way inside it.
   - Cause: HeadYaw is "toward the character's left" (+X; UpdateLook's Yaw = atan2(D.X, D.Y), the eyes' Eye.X too), but
     FQuat(+Z, +a) takes +Y (the face) toward -X, the character's right (the hero's look says it: "look-right is +Z
     yaw"; the rig: Blender faces -Y with its left +X, imported Y-flipped to face +Y with its left +X).
   - Fix: the neck/head yaw is turned by -HeadYaw. Needs a look in the engine to confirm (shoot: a townsperson within
     6 m with the camera to their left: head and eyes both toward it).
5. HIGH, LyudBodyAnim.cpp:1496 UpdateLook (gestures.md): over-the-shoulder looks dropped past 70 deg. FIXED.
   - Seen: Passing's goodbye (friend behind) waved forward with the head straight.
   - Fix: a look somebody asked for (SetLookCandidate this update + Attend running: ANpcBody::LookAtPoint) reaches to
     125 deg (not on a bike). Past 50 deg off the back twists (new proxy ChestYaw, spine_01/02/03 0.3/0.35/0.35 about up,
     up to 45 deg, LyudMotion::Damp 0.35 s; Smooth 0: Dt*2.5 ease), the head goes on round past its old 35 cap up to 60
     (max(old share, what the eyes' 28 can't cover)), the eyes the rest: 45 + 52 + 28 = 125. The camera's default look is
     still 70 deg and unchanged except that a target at 63-70 deg is now reached (head up to 42). The nod's axis is now
     the head's own sideways axis as turned (it was the mesh's X: a tilt once the head faced far round). Chest-anchored
     gesture goals (the wave) follow the twist, since LyudGesture::Apply runs after Procedural.
6. LOW, kids' idle tempo (clips.md 12, holds.md). FIXED here (LyudBodyAnim.cpp:1018, header KidTempo).
   - The instance works out the mesh's hip height once per asset (as ANpcBody::BodyScale): hips under 0.85 of Guy_a's
     idle loops go up to 12% quicker (a 0.72 child: ~8%). Loops only, not on the move, not one-offs.

## Not fixed (others' files)

7. MED, BodyGestures.cpp:570 LyudGesture::Apply `TurnDeg(Pose, N.Key, Z, G.HeadYaw * N.Value)`: the same sign slip as 4.
   FLyudGesturePose::HeadYaw is documented "toward the left", but +Z turns the face right. Symmetric sways (LookSky,
   LyudYardGames 145/186) don't care; Torch (BodyGestures.cpp:545, `14 * Sw * MainSide`) now turns the head away from the
   beam, CheckWatch (:274 `MainSide * 8`) the other way from what was meant. Suggested fix (gestures owner): `-G.HeadYaw`
   there (and check HeadRoll's sign the same way: -Y about the forward axis).
8. LOW, LyudBodyAnim.cpp:993 the staleness test (0.6 s of dilated world time): under heavy time dilation with URO skips a
   clip change in view can pop (clips.md 15). Left: real time would make every body stale after a pause.
