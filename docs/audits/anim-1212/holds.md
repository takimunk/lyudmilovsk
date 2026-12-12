# holds: findings (ANpcBody / UPeopleLifeSubsystem in PeopleLife.cpp/.h, ULyudHandOff) - 2026-12-12

Line numbers are from after my edits. Files edited: Private/People/PeopleLife.cpp, Public/People/PeopleLife.h,
Private/People/LyudHandOff.cpp, Public/People/LyudHandOff.h. Nothing compiled (no UE here). tools/check_unity_names.py: clean.

1. HIGH. PeopleLife.cpp:3915, ANpcBody::Drive. FIXED (from callers.md, verified).
   - What you see: a body driven with bSnap and Pose Walk slides along in the idle pose. Example: the train conductor
     walking his car (LyudTrainPassenger.cpp:601). Every townsperson also stood still for the first frame they were shown.
   - Cause: a snap resets ShownVel to 0. GaitSpeed came from ShownVel, so the "legs go by what the body does" block
     turned Walk into Stand.
   - Fix: with bSnap, GaitSpeed = the caller's Speed.

2. HIGH. Two people talking (the life's Partner pair). PeopleLife.cpp:1464-1487 (Present), Drive Talk/Sit at 4118/4147,
   chatter at 4028. FIXED.
   - What you see: both partners played the same random mix (Talk, Talk, Nod, Talk, FoldArms), and both mouths moved the
     whole time. Two people talked at once, or both nodded at once. Nobody listened.
   - Fix: Present gives each pair speaking turns from the world clock (ANpcBody::SetTalkTurn, used for one Drive only).
     Each pair has its own uneven rhythm: two sine waves with a hash-chosen period and phase, about 4-8 s per turn. It
     keeps no state, so a pooled body or one driven every third frame agrees with its partner.
     - Speaker: the Talk clip, mouth moving. Listener: Nod / StandIdle / FoldArms / ShakeHead, mouth still. The order
       starts with a nod or with standing easy, chosen by seed.
     - Seated pair: the speaker plays SitTalk and chatters, the listener plays SitIdle.
     - Whoever is saying a bark (TownTalk's Chatter) takes the turn, and their partner listens.
       New: ANpcBody::IsChattering().
     - With no partner, a body that is chattering (a host or a passenger with a line) counts as speaking.
   - Facing: checked. The sim turns both partners to face each other at TalkStart and again on arrival
     (PeopleSim.cpp:5291, 5741). No defect.

3. MED. PeopleLife.cpp:4147, Drive case Sit. FIXED.
   - What you see: a person alone on a bench played SitTalk, gesturing as if talking to nobody, a third of the time.
   - Fix: SitTalk now plays only for a speaker (turn 1). Everyone else seated plays SitIdle.
   - Trade-off: a person sitting alone now has a single seated loop. The instance adds the look about, breathing and
     RateJitter on top.

4. MED. PeopleLife.cpp:3946-3955, Drive bBed. FIXED.
   - What you see: after GetUp the first step away glided about half a metre and the body snapped a quarter turn.
   - Cause: in bed, ShownPos was the middle of the mattress while the actor stood 55 cm to the side. Facing was the
     bed's yaw, but the person faces the actor's +Y, which is that yaw minus 90 degrees.
   - Fix: in bed, the spring point is set to the actor's standing point and Facing to (MeshYaw + 90). The walk away now
     starts from where the body really stands.

5. MED. Hand-offs. LyudHandOff.cpp:265/276/385/400, plus ANpcBody::GetWearer and ResetForNewPerson Wearer++. FIXED.
   - What you see: a pooled body could be released and handed to somebody else within one Present call, so ULyudHandOff
     never saw it hidden. The new person then stood with the last wearer's ticket or gift on their hand for up to 3 s,
     and could even be made to reach toward the hero.
   - Fix: each give records the body's wearer count. When the count changes, the give is dropped (prop destroyed, no
     reach).

6. MED. Hand-offs while the hands are full. LyudHandOff.cpp:276/385, new ANpcBody::HandsFull (PeopleLife.cpp:3493).
   FIXED.
   - What you see: a person holding a newspaper, spade or rod, or with the Read book or the Eat spoon in hand, was given
     the ticket in hand_l, the hand on the newspaper. DriveManner does not reach with full hands, so the thing floated on
     a busy hand.
   - Fix: the give waits while HandsFull() is true, as it already did for a busy hero hand. After 4 s it is dropped
     unshown, as before.
   - Hero holds: checked. Every exit path calls ClearHold(this), with Offer priority, and the reach component's stale
     timeout covers a torn-down subsystem. No hold leaks found.

7. MED. PeopleLife.cpp:1088 BodyFor (pooled path), plus ANpcBody::SetComputerClip. FIXED.
   - What you see: a pooled body kept its first wearer's computer clip and styles (ComputerStyle / WorkStyle and the
     cached "Computer" clip). The next person of the same look at a computer or at work typed in the first one's style.
   - Fix: the pooled path re-applies the new person's clip, which resets the styles and drops the cached clip.

8. LOW. Body reuse audit, ResetForNewPerson (PeopleLife.cpp:3450ff). FIXED where it leaked.
   - Already reset: props, stand, blanket, pusher, torch, put-down, reach, look, chatter. ForgetPose resets the role,
     clip, placement and skate lean, and Anim->ResetForNewPerson resets the gesture, fists, bike pose and computer.
   - Added: TalkTurn, RecentSpeed (the last wearer's speed capped the new one's gait for a moment), bLookHeldOff and
     Wearer.
   - Checked, no leak: the manner prop's mesh stays but is hidden with fade 0, and SetManner replaces it. Train and
     cable-car riders get SetManner(0).

9. LOW (from clips.md #13). PeopleLife.cpp:4011-4026. FIXED.
   - What you see: during LieDown / GetUp, with the body on its side and eyes open, the head turned toward the player
     and rolled on the pillow.
   - Fix: no look candidate during Transit 3/4. Afterwards it is given back (ClearLookCandidate, unless LookAtPoint
     holds it).

10. LOW (from clips.md #12). PeopleLife.cpp:3815 PlayVaried. FIXED (partly).
    - What you see: kids stood with their arms folded like grown-ups.
    - Fix: for BodyScale < 0.8, FoldArms is swapped for the role's own clip.
    - Not done: the suggested ~10% faster idles for kids. RateJitter in LyudBodyAnim already varies tempo.

11. LOW (from clips.md #11). FIXED.
    - ShakeHead was never played. It is now one of six listener variants. Phone is left out (no phone prop).

NOT FIXED / for others
- clips.md #10 (PeopleSim.cpp, not mine): Work at a seated place gets a cut SitDown and no StandUp when leaving.
  Owner: PeopleSim.
- Kids and manner props: PeopleManners.cpp already gates habits and defs by age (MinAge/MaxAge, P.Age). No kid-only
  prop leak found from the body side.
