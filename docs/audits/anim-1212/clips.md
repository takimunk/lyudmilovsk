# clips: findings (how the body anim instance plays and blends A_Human_* clips)

Owner of: Private/People/LyudBodyAnim.cpp, Public/People/LyudBodyAnim.h (ULyudBodyAnimInstance / FLyudBodyAnimProxy).
Line numbers are as of 2026-12-12, after my edits. Other agents edited PeopleLife.cpp in parallel, so its numbers may move.

How it works: the instance is a one-clip player with a cross-fade (PlayClip/SetClipRate). It doesn't choose the clips for
townsfolk. ANpcBody::Drive/Play/PlayVaried in PeopleLife.cpp do that. Inside this file it chooses only the computer
loops (UpdateComputer: PC_Type/Game/Scroll/Read/LeanBack/Stretch/Gamepad) and the placed people's level clip. All the
names it uses exist in blender/humans/clips.json: PC_* (7), plus SitIdle/Walk/etc. from PeopleLife's PeopleClip.

## The earlier (cut-off) agent's edits: reviewed

Every new member is declared in the header and initialized (LastUpdateWorld = -1e9, MouthPhase 0, BreathPhase was
already there). I kept them all and fixed one regression (1b).

1. HIGH, LyudBodyAnim.cpp:676 PlayClip + :928 NativeUpdateAnimation + :889 ResetForNewPerson. FIXED (earlier agent, kept).
   - What you see: a body that was off screen (OnlyTickPoseWhenRendered: townsfolk, placed people, booth owner) comes into
     view and blends from the pose it last showed, possibly minutes earlier. For example, someone who sat down unseen
     rises out of a walk pose into the seat.
   - Fix: LastUpdateWorld records the time of the last update. PlayClip on a body not updated for more than 0.6 s takes
     the clip at once. A pending blend start is dropped when the body comes back after a gap. A pooled body's next wearer
     starts at once.
   1b. MED, regression from (1), FIXED by me (LyudBodyAnim.cpp:295, proxy TakeWait in the header).
   - The earlier change held Alpha at 0 until an evaluation took the starting pose. That is right for a long frame or
     URO-skipped evaluations.
   - What you see: a body that is updated but not drawn (default AlwaysTickPose, e.g. the sailing crews' bodies, which
     set no tick option) never evaluated. When it was next drawn, it blended from its stale last pose.
   - Fix: after a whole blend time of updates with no evaluation (at least 0.25 s), the pending blend is dropped and the
     new clip is simply on.
2. MED, LyudBodyAnim.cpp:667 PlayClip. FIXED (earlier agent, kept).
   - What you see: the same one-off asked for again was ignored (only the rate changed). It stayed on its last frame and
     StartTime was dropped. Example: a pooled body whose next wearer sits down as the last one did, or a dinghy
     tack/gybe clip repeated.
   - Fix: it now restarts when it has played out, or when asked "at once" (BlendTime 0).
   - Checked every caller: ANpcBody::Play calls PlayClip only when the clip name changes, and BoothOwner/DinghyCrew/
     SailLaunch call it only on state changes. So nothing re-asks every frame, and a one-off can't restart in a loop.
3. MED, LyudBodyAnim.cpp:733 CurrentClipPhase. FIXED (earlier agent, kept).
   - Cause: a one-off at its end returned Frac(1) = 0. Anything waiting for phase >= 1 never got there.
   - No current caller reads the phase of a one-off (walk/run phase match, skate swing, dinghy hiking family: all loops),
     so this is latent.
4. LOW, LyudBodyAnim.cpp:371 Evaluate. FIXED (earlier agent, kept).
   - Cause: in lyud.Anim.Smooth 0's cross-fade path, PoseFor kept pointing at an old LastClip. Switching Smooth back to 1
     could start a blend from that stale pose. Now PoseFor is cleared.
5. MED, LyudBodyAnim.cpp:796 NativeInitializeAnimation. FIXED (earlier agent, kept).
   - What you see: a placed club person at a computer had no clip at all until the PC loops finished loading in the
     background (rest pose, arms out). If they never loaded, that lasted for good.
   - Fix: their own seated loop plays meanwhile, at a random phase.
6. LOW, LyudBodyAnim.cpp:779, :1623. FIXED (earlier agent, kept).
   - What you see: everybody made together (the club at level start) breathed in step, and the voiceless chatter's
     syllables were the same sine of each body's Clock.
   - Fix: a per-person BreathPhase and MouthPhase. I also re-roll them for a pooled body's next wearer (ResetForNewPerson).

## Mine

7. MED, missing variety. LyudBodyAnim.cpp:705 ShownRate, used by PlayClip/SetClipRate; header RateJitter. FIXED.
   - What you see: every idle loop (StandIdle, FoldArms, Talk, SitIdle, Eat, Read, Sleep, the sailing loops) played at
     exactly the rate the caller gave, the same for everybody. Phase offsets differ (ANpcBody::Play starts at
     GetUniqueID*0.618), but two people side by side still sway with the same period for ever.
   - Fix: each person gets a tempo of 0.93..1.07, rolled at init and again per pooled wearer. It applies only to loops,
     and not while on their feet and moving more than 20 cm/s. A walk or run keeps the rate its speed needs (no foot
     slide), and one-offs keep their timing (SitDown/StandUp are timed to the sim's 2.4 s transit).
8. LOW, LyudBodyAnim.cpp:1083 UpdateComputer. FIXED.
   - What you see: the one-off PC_Stretch was played at a jittered rate (0.9..1.1), but its end was timed at rate 1. At
     0.9 it was cut about a tenth short, arms still up, into the next loop. At 1.1 it froze on its last frame for a
     moment.
   - Fix: the end time is now length / rate.
9. LOW, LyudBodyAnim.cpp:1252 UpdateBody. FIXED.
   - What you see: when someone left the computer (StandUp), the desk hand-IK faded with a ~0.33 s time constant. For
     the first second of rising, the hands were still pulled toward the desk top.
   - Fix: off the computer altogether, it lets go about 3x quicker. Switching between PC loops keeps the old easing.

## Not fixed (other owners / needs assets)

10. MED, PeopleSim.cpp:4441 (Settling for EPose::Work: `Transit = 0.5f`) and :4497 (Leaving only for IsSeated/Sleep).
    - Owner: PeopleSim.cpp (+ PeopleLife Drive).
    - What you see: a worker at their desk (the clerk; Work uses the seated PC_* loops through WorkStyle) gets 0.5 s of
      the 2.4 s SitDown clip, still standing, then a 0.6 s blend into a seated loop: a drop into the chair. Leaving work
      has no StandUp transit at all, so they go from a seated PC loop straight to walking (0.4 s stop blend): a pop up out
      of the chair.
    - Fix: either use SitSeconds and a Leaving transit for Work when the work place is seated, or make Work's place not
      seated.
11. LOW, PeopleLife.cpp ANpcBody::Drive, Talk/Look/Stand variants.
    - Owner: PeopleLife.cpp.
    - ShakeHead and Phone are in clips.json but no code plays them (grep finds no caller). ShakeHead would fit a
      listener's variants (another agent just added a TalkListen role: { Nod, StandIdle, StandIdle, FoldArms }; one
      ShakeHead there would make a "no" now and then).
    - Phone (right hand shaped "phone") must only be used with a phone prop in that hand, or it is an empty hand at the
      ear: leave it out until there is one.
12. LOW, kids. PeopleLife.cpp.
    - Owner: PeopleLife.cpp / characters.
    - There is no notion of a child in body animation: a kid is a scaled grown-up (BodyScale) and gets every grown-up
      clip, including FoldArms in the Stand/Look/Talk variants and adult SitTalk. The instance handles the scale itself
      correctly: foot IK offsets are divided by the component scale, desk IK is in mesh space, stride is in clip space.
    - Suggestion (no new clips): in PlayVaried, for BodyScale < 0.8 drop FoldArms from the variant lists and play the
      idles ~10% quicker (a fidgety child).
13. LOW, LyudBodyAnim.cpp:646 Procedural head turn.
    - Owner: mine; not fixed because the instance doesn't know the body is lying and a height test risks swimmers.
    - What you see: the look-at turns the neck and head about the component's up/X axes. For a body lying on its side
      during LieDown/GetUp (3 s, eyes open), a player within 6 m in front makes the head roll on the pillow instead of
      turning. Sleep itself is fine (eyes shut, the look goes to 0).
    - Fix: ANpcBody could call SetLookCandidate(..., false) while Transit is 3/4 (PeopleLife.cpp, Drive).
14. LOW, LyudBodyAnim.cpp:1074/1078 UpdateComputer.
    - What you see: if a PC_* asset is missing, the null result stays in PcClips and LoadObject is retried every 5 s per
      body. A life body at a computer meanwhile holds SitDown's last frame (ANpcBody sets Playing=Computer and starts no
      clip). It is seated, so it doesn't look broken, but it is frozen. Not a case today: all 7 PC clips are in clips.json.
15. INFO, transitions (checked, no defect found in this file).
    - SitDown/StandUp/LieDown/GetUp are one-offs clamped at their last frame. The life ends them by time (2.4 s / 3 s
      transit), not by clip phase, so none can stick. If a clip is longer than its transit, it is cut and the next clip
      starts with the offset blend (0.3 s, the "quick" set). Interrupting a transit (a state change mid-clip) can't pop:
      the Smooth path blends from whatever pose was on screen.
    - Walk/run: phase-matched on the same foot (ANpcBody::Play), rate x stride split (SetStride -> StrideScale, applied by
      the leg IK only while on feet and only in Smooth mode).
    - Breathing, lean and the head look are additive in component space, and decay when off the feet.
    - Possible nit: the 0.6 s staleness test is on dilated world time, so under heavy time dilation (x10+) with URO
      skips, every clip change becomes instant (a pop) while the skip lasts.
