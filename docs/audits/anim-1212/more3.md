# more3: findings (round 3), restaurant guests, kites, sailing crews, winter play, the rest unowned

Paths are under unreal/Lyudmilovsk/Source/Lyudmilovsk. Line numbers are after my edits. Nothing compiled (no Unreal here);
tools/check_unity_names.py: 325 files, 0 duplicated names, 0 shadowed. Round-1/2 review: none of my files were touched by
fefafe47 or 9c06055d (`git diff --stat fefafe47~1 HEAD` on them is empty), so there was no earlier diff to check.

Two headers got small state additions. Only my .cpp files use the fields: Public/Restaurant/LyudRestaurant.h (FProp: HandAt/HandVel/HandW/HandWVel/
bHandsSet/bHandsOn) and Public/Kite/LyudKite.h (FFlight: ArmW/ArmWVel/ArmSteer/ArmSteerVel/bArms).

## Fixed in my files

### HIGH - Private/Restaurant/LyudRestaurantGuests.cpp:338-354, 434-439: the guest's menu card floats 16 cm beyond their hands
- Seen: a guest reading the menu held their fists in the air in front of the chest, with the card hanging a hand's length past them.
- Cause: the card's rotation was MakeFromZX(Z = back/up). SM_RT_MenuCard (blender/restaurant/tableware.py menu_card) is a flat
  24x32x1.2 cm card with +Z out of the cover and its origin at the back face's middle. So "Up" was the card's normal, and
  `C - Up * 16` moved it 16 cm along its own face normal, away from the hands. The hands' axis and fingers also ran along that
  normal, so they held nothing.
- FIXED: the cover faces the eyes, tilted back 45 degrees. The hands hold the middle of the side edges (24 cm apart): the axis
  runs along the edge, the palms face the card, the fingers wrap round behind it, radius 0.6 = half the thickness. The card is
  placed from the two sprung grips (lower half in the hands, its back face 0.6 cm behind them).

### HIGH - LyudRestaurantGuests.cpp:248-460 (TickGuests): the guests' arms pop
- Seen: the arms jumped in one frame from the lap to the card, back when they ordered, up to the fork when the food came, and
  down when the plate was empty or the camera passed 25 m.
- Cause: SetBikeRider with Weight 1 or an empty pose. The bike-rider solver does no easing of its own (LyudBikeRider.cpp:171).
- FIXED: each hand's grip springs (LyudMotion::Damp, 0.12 s) from where the body's own clip has the hand (first frame) to the
  card, the fork or the table. The whole pose's weight springs in and out (0.2 s). The card and the fork are placed from the
  sprung hands, so they stay in them. `lyud.Anim.Smooth 0` snaps everything as before.

### HIGH - LyudRestaurantGuests.cpp:286: after getting up, a guest walks off with an arm stretched back to the plate
- Seen: when the life stood a guest up, for up to 2 s (the seat scan in TickProps runs every 2 s) the right arm stayed IK'd to the
  bite path over the plate, or both arms stayed on the card, while they stood up and walked away.
- FIXED: every frame TickGuests checks the person's activity state (GetActivityState is the cheap read). Still Doing an eat-out
  activity, within 90 cm of the seat, and within 25 m of the camera means the hands stay posed. Otherwise the pose eases out and
  is then cleared once (bHandsOn). With the pose off, the fork stays at rest in the hand and no bite is eaten. TickProps resets the
  hand springs when another body is drawn for the same guest.

### MED - LyudRestaurantGuests.cpp:322-334: waiting for the food (and after the plate is empty), the guest spoons air
- Seen: between ordering and being served (the cook time plus the waiter's walk), and after finishing, the life's Eat clip ran:
  the spoon went from a bare table to the mouth, over and over.
- FIXED: both hands rest on the table's near edge either side of the plate (clear of the cup at slot 1), palms down and loosely
  curled. While eating, the left hand rests there too. (The life's own spoon is still in the right hand: see "Not mine" B.)

### MED - LyudRestaurantGuests.cpp (old :322-325): no utensil mesh left the last pose frozen
- Cause: when the fork, spoon or chopsticks mesh failed to load, the code hit `continue` without setting a pose, so the arms
  stayed wherever the last frame left them (often on the card).
- FIXED: with no utensil the hands go to the table rest.

### LOW - LyudRestaurantGuests.cpp:381: every guest takes a bite every 7.0 s
- FIXED: each guest has their own pace, 6-8.5 s per bite (by person id), on top of the existing phase offset.

### HIGH - Private/Kite/LyudKite.cpp:427 (KiteFlyerArms), 2168-2208 (TickTown): townsfolk fly kites with their arms hanging
- Seen: fly_kite / _delta / _stunt / _dragon use the life's "look" pose. The flyer stood in the idle look clip with the arm at their
  side and the fist closed (HoldInFist), the line rising from by the knee. A stunt flier's two lines came from two hanging fists.
  The head wandered (or watched the hero) and never followed the kite.
- FIXED: while the line is out (not wound in, caught, snapped, or while they hold the hero's kite as helper), the arm IK holds the
  right fist (two fists a shoulder's width apart for a stunt kite) about 34 cm out in front of the chest toward the kite. The fist
  is thumb up with the line coming out of the top. The arm turns at most 60 degrees from where the body faces, and the higher the
  kite, the higher the hands. On a stunt kite the hand on the steered side is pulled back up to 13 cm, by the eased F.Steer. The
  weight eases in and out (0.3 s). The pose is let go when the flight is dropped (activity over). The head is given
  LookAtPoint(kite) every frame. The line's start (FistOf) reads the posed hand, so the line leaves the raised fist. Sizes scale
  with the body's size (children).

### MED - LyudKite.cpp:2553-2566: the owner of a kite caught in a tree "looks up at it" for one frame
- Cause: LookAtPoint ran once every 2.5 s. A look candidate lasts only one anim update (LyudBodyAnim.cpp:1014-1022 consumes
  bCandidateGiven), so the head only twitched toward the kite. For the rest of the 3 s attend it looked at the hero, if he was
  within 6 m.
- FIXED: the owner looks at the kite for 3 s out of every 6 (a wander in between), with the look given every frame.

### MED - Private/Sailing/LyudDinghyCrew.cpp:541-565: a fleet's crews sit and hike in step
- Seen: boats put out together (race starts, the school's line) played the same seated, hiking and bailing loop from frame 0,
  in step across the fleet.
- FIXED: a seated loop taken up fresh (not the hiking family's phase hand-over, which still carries CurrentClipPhase) starts at
  the sailor's own point in it (hash of the person key and the slot, times the clip length). The same applies to the seated
  stand-in.

### LOW - Private/Sailing/LyudSailLaunch.cpp:550-554: coach launches' drivers steer in step
- FIXED: the Sail_Coach_Drive / SitIdle loop starts at the driver's own point (by DriverKey).

### LOW - Private/Winter/LyudWinterPlay.cpp:1923-1928: snowball-fight children don't look at the hero
- Seen: children threw at the hero and "pointed" at him while their heads wandered.
- FIXED: each child in the fight gets LookAtPoint(hero's view location) every fight tick.

## Not mine, or not fixed

### HIGH (PeopleLife owner) - Private/People/PeopleLife.cpp:1484 (line moves with others' live edits): the life's LookAtNothing() wipes other features' looks
- Each frame, every shown townsperson with no manner look gets Body->LookAtNothing(). When bLookGiven is set, that calls
  ClearLookCandidate(). A look another feature gave the same frame (TownTalk's speaker/listener heads, the friends' talk, the kite
  flyers and owners, the snowball children, anything through ANpcBody::LookAtPoint) is wiped before the body's next anim update
  whenever that feature ticks before the life. Actors tick before tickable subsystems, and the order among
  UTickableWorldSubsystems is not defined, so whether such a look works at all depends on tick order.
- Suggested: drop the LookAtNothing() call there. The candidate is consumed every anim update anyway (LyudBodyAnim.cpp:1022), so
  there is nothing to clear. Or keep a flag set only by the life's own LookAtPoint a few lines above and clear only that one.

### HIGH (PeopleLife / LyudBodyAnim owner) - PeopleLife.cpp:4126 PlacePoseProp: the Eat clip's spoon stays in a hand a caller has posed
- Seen: restaurant guests hold the menu card with the life's spoon sticking out of the right fist, then eat with the
  restaurant's fork or spoon with the life's spoon in the same hand. With the new table rest, the spoon now lies in the resting
  right hand.
- Suggested: in ULyudBodyAnimInstance add `bool HandsPosed() const { return BikePose.IsActive(); }`, and in ANpcBody::Drive show
  no pose prop when it is true: `PlacePoseProp(Transit != 0 || MannerProp->IsVisible() || !bRealPoseClip || (AnimI && AnimI->HandsPosed()) ? 0 : ...)`.
  I can't do it from LyudRestaurantGuests.cpp: the life sets SetPoseProps and places the prop every frame, after the restaurant's
  actor tick.

### MED (mine, not fixed) - LyudKite.cpp:1716: the kite helper holds the hero's kite "up" with nothing in their hands
- Sim.HeldAt = body + 200 cm: the kite hangs over their head while the body plays whatever the life gives it (arms down).
  Suggested: the same arm IK as KiteFlyerArms with both hands up at HeldAt ± 15 cm (needs eased state on ULyudKiteFlying).

### MED (PeopleSim owner) - town kite flyers face the activity slot's yaw, not the kite
- The arm turn is clamped at 60 degrees. A kite behind them gets a forward-side arm, and a head capped at 70 degrees: the wide
  125-degree look is off under any bike-rider pose (LyudBodyAnim.cpp:1501). Suggested: the sim turns fly_kite* people to face
  downwind (the wind is in FWorld::Wind).

### LOW (BodyGestures owner) - LyudWinterPlay.cpp:1960: the snowball "throw" is the point manner, after the ball has gone
- No overarm throw gesture exists. SkipStone is a low sidearm whip at T≈1 s, so it doesn't fit and its timing is wrong.
  Suggested: an EManner::Throw gesture (arm back over the shoulder, whip forward at ~0.4 s), with WinterPlay launching the ball at
  the whip.

### LOW (mine, not fixed) - LyudRestaurantGuests.cpp: a guest's drink (Pr.Cup) is never touched
- Ordered drinks just stand there. A sip every few bites (the left hand to the cup) would fit the same IK.

### LOW (mine, not fixed) - LyudDinghyCrew.cpp:606: the two-person dinghy's crew (slot 1) has no hands on the jib sheet
- CrewHands is for slot 0 only, so the crew's hands are the clip's own.

### LOW (mine) - LyudRestaurant.cpp:2137: TickGuests runs only with the camera within 80 m
- A guest who gets up while the camera is farther keeps the IK until the camera comes back or the body is pooled
  (ResetForNewPerson clears it). They are too far away to see.

### Checked, nothing to fix
- Private/Railway/LyudTrain.cpp (only lists bodies to keep the hero off occupied seats), Private/Winter/SnowNear.cpp (footprints
  only), Private/Restaurant/LyudRestaurant.cpp (no body animation beyond the guests file and the hero's knife).
- Unowned human-driving code found: Music/LyudInstruments.cpp (listeners sway/clap through ReactManner; the gestures have a
  per-person phase, so they are not in sync), Photo/LyudPhoto.cpp (ReactManner), Cruise/Sea/Look (barks only). There is no
  separate cinema, sanatorium, fishing or hero-room body code: those people come from the life (PeopleLife).
- Skating is all in PeopleSim/PeopleLife (the Walk clip slowed, plus the skate lean), not in Winter*.
