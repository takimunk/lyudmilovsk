# more4: findings (round 4), the kite helper's hands, the cadet crew's jib sheet, guests' sips, an overarm throw

Paths are under unreal/Lyudmilovsk/Source/Lyudmilovsk. Line numbers are after my edits. Nothing was compiled (there is no
Unreal here). tools/check_unity_names.py: 325 files, 0 duplicated names, 0 shadowed. The mannersim compile with run.sh's
flags (-Wall -Wshadow) printed no warnings.

Header changes:
- Public/Kite/LyudKite.h: TickHelperArms, HelperFace, HelperArms, HelperArmW/Vel, HelperArmsAt.
- Public/Restaurant/LyudRestaurant.h: ALyudRestDish::LeaveSaucerOnTable, defined in LyudRestaurantGuests.cpp. FProp gets
  SipIn, SipT and Sips.
- Private/Sailing/LyudDinghyImpl.h: LyudSailKit::CrewJib* inline helpers and JibClew. Rope[2] becomes Rope[4].
- Private/People/PeopleManners.h: EManner::Throw, added at the end so the existing numbers stay.

## Fixed

### MED - Private/Kite/LyudKite.cpp:483-531, 1697-1699, 1773, 2252, 2391-2450: the kite helper holds the hero's kite with empty, lowered hands
- Seen: during a long launch the helper stood in the life's clip with their arms down. The hero's kite hung 2 m over their feet,
  so its 95 cm sail with the tail 40 cm under the bridle went through the top of their head. A child helper "held" it at an
  adult's height.
- FIXED:
  - The kite is now held up over the head and 28 cm out toward the hero. The height is 195 cm times the body scale, so a
    child holds it lower. The direction toward the hero is taken flat when the helper takes the kite (HelperFace).
    KiteHelperHoldAt sets both the LongLaunch point and Sim.HeldAt every frame, so the kite and the hands agree.
  - Both arms go up through the bike rider's arm IK (KiteHelperArms). The hands grip the sail's sides, 18 cm either side of
    the keel and 8 cm under the bridle point:
    - grip axis vertical, palms on the sail, fingers round its edge toward the hero;
    - Close 0.7, radius 1 cm;
    - the left hand takes the side on the body's left.
  - The pose weight eases in and out over 0.3 s (LyudMotion::Damp). After the kite is let go, the hands ease down from where
    it was, then the pose is cleared once. With `lyud.Anim.Smooth 0` the pose snaps.
  - If the helper is a town flyer, TickTown no longer poses their own line's arms while TickHelperArms owns the body. The
    ease starts from the flyer's current ArmW, so the arms don't drop to the sides and come back up.
  - If the body goes back to the pool, the state is dropped.
- Not done: the grips are sized for the diamond. On a delta or stunt kite (sails up to 78 cm half-span) the hands hold near the
  spine, not the leading edges.

### LOW - Private/Sailing/LyudDinghyCrew.cpp:605-618, 657-679; LyudDinghyBuild.cpp:975-1000; LyudDinghyImpl.h:61-81: the cadet's crew has no hands on the jib sheet
- Seen: the second body (slot 1, Crew_Jib) trimmed with its fists closed round nothing. No jib sheet was drawn, and the arm IK
  (CrewHands) covered the helm only.
- FIXED:
  - CrewHands now also runs for slot 1 on the cadet, under the same conditions as the helm: sitting, sail clips baked, near,
    weight eased by HandWeight. Both hands go on the jib sheet where Sail_Crew_Jib has them at frame 0, using
    blender/humans/sail_grips.json's port grips, palms and fingers for "jib" and "jib_tail". They are mirrored to starboard
    and scaled by ClipScale, the same way the helm's sheet hand is.
  - The grip axis runs from the lee fairlead to the forward hand, as the helm's runs from the ratchet block.
  - MoveParts draws the jib sheet in two rope pieces (the new Rope[2] and Rope[3], named JibSheet0/1, with the same rope mesh
    and tint as the mainsheet):
    - clew to fairlead: the clew is turned with the jib (Def.Jib plus JibAxis by -O.Jib, from the code-built jib's (-100, 0, 14));
    - fairlead to the crew's forward hand: drawn only while the crew's hands are on it.
  - The fairlead is on the lee side deck: Def.Jib.X - 120, half-beam - 9, HelmSeat.Z - 6.
  - Other classes hide both pieces. ApplyLod and ShowParked loop over all ropes already.
- Check on the Mac: the fairlead's position is my estimate. If the imported SM_Sail_Cadet_Jib's clew is not where the code-built
  jib has it, the clew piece starts off the sail.

### LOW - Private/Restaurant/LyudRestaurantGuests.cpp:23, 46-63, 318-328, 415, 452-506, 552-556 (+ :178-186 in TickProps): guests never touch their drinks
- FIXED: every guest with a drink now takes a sip now and then, with the right hand:
  - When: only while the hand is free (no menu card, no fork), so while waiting for the food, after eating, or when they only
    ordered a drink. Each guest has their own timer: the first sip after 5-17 s (by person id), then every 14-30 s (by id and
    sip count).
  - The sip lasts 3.6 s, eased like round 3's arms. The target moves along SmoothStep phases and the hand springs to it
    through the existing HandAt spring:
    - reach to the cup;
    - close round it, with the grip on the cup's axis, radius = the cup's radius (2-5 cm), palm onto it from its right,
      fingers forward;
    - lift to the lips (head + forward 10 + radius, down 9) and tip it 35 degrees toward the face;
    - lower and set it back on its rest;
    - let go and return to the table edge.
  - The cup follows the sprung hand while held and is set back exactly on RestTransform at release.
  - Each sip takes SmallBite off the drink (SetLeft lowers the fill).
  - A cup on a saucer leaves the saucer on the table (LeaveSaucerOnTable, the same as StartEating does for the hero). The cup's
    EndPlay already removes it.
  - If the guest gets up, the body changes, or the cup is cleared mid-sip, the cup goes back to its rest and the sip ends.
  - A dish that arrives mid-sip waits: its fork lies at the plate and the bite clock pauses until the sip is over.
- Not done: no sips while they are eating. The fork is in the right hand and the cup stands on the right.

### LOW - BodyGestures.cpp:616-642, PeopleManners.h:93-95, PeopleManners.cpp:18, Private/Winter/LyudWinterPlay.cpp:1943-1954, 1971: no overarm throw; the snowball "throw" was a point after the ball had gone
- FIXED:
  - New manner `throw` (EManner::Throw), added after Serve. ClipFor's and DriveManner's sail ranges are SailRig..SailCheer,
    so they don't change, and the static_assert still holds. Passing's "busy" test (`>= SailRig`) now covers Throw too, so a
    child mid-throw doesn't wave back.
  - The gesture runs about 0.9 s, all on the head anchor (an anchor change would send the hand back to the clip first). By
    phase:
    - The ball is held at the chest, cupped (curl 0.55).
    - Wind-up (0-0.28 s): the hand goes up behind the shoulder, palm toward the target, and the other arm goes out toward it.
    - Whip (0.32-0.5 s): over the shoulder forward to the release. The fingers open.
    - Follow-through (0.52-0.75 s): down across the body. The other arm tucks in.
    - The back leans back, then forward. The throwing shoulder drops in the wind-up and comes over in the follow-through
      (MainSide).
    - Left-handers throw with the left (M/O from bLeftHanded).
  - LyudWinterPlay asks each fight child for ReactManner("throw", 0.9) in the window 0.5-0.3 s before their FKid::NextThrow,
    so the hand comes past the head as the ball leaves. Once the throw is going, later calls are refused, so it starts once
    per throw. The old `ReactManner(Id, "point", 0.7)` after the ball is gone.
  - No manners.json row: React works with RowOf = -1 (DefOf null, no prop).
  - tools/mannersim/mannersim.cpp exempts Throw from "every manner has a row" and from "every manner is seen", the way the
    sail_ manners are exempted. New checks: "a throw can be asked for, with no row of its own" and "... and is over within
    the second".
- mannersim: run from a mirror root (/tmp/mroot, symlinks to the checkout with the rebuilt Saved/PeopleSim/animals/
  animal_world.bin in AnimalsData; the committed one is an LFS pointer). The baseline is this tree with HEAD's
  PeopleManners.{h,cpp} and mannersim.cpp.
  - Baseline: 1 FAIL, PeopleSim's known one: "a grown-up goes out with the child who goes out to play (28 of 325)".
  - After: the same single FAIL. The output is identical apart from the two new ok lines.

## Not mine

### LOW (LyudBodyAnim owner) - Private/People/LyudBodyAnim.cpp:1446 UpdateGesture: the 180 cm/s cap on gesture hand goals slows the throw's whip
- The whip is ~45 cm in ~0.18 s, so the cap stretches it to ~0.25 s (the hand reaches the release ~0.55-0.6 s in, not 0.5).
  It still reads as a throw. The release window in WinterPlay was set with this in mind.
- Suggested: a per-gesture pace, e.g. `FLyudGesturePose::HandPace` (default 180), set to ~450 by BodyGestures for
  EManner::Throw and passed to BodyAnimFollow instead of the constant.

### NOTE (docs owner) - docs/town_manners.md: list `throw`
- Reactive only (no manners.json row), asked for by the snowball fight (LyudWinterPlay). Kids who throw at the hero do it.

### NOTE - the town kite flyers facing downwind (more3's MED for PeopleSim/PeopleLife) is in the working tree now
- See PeopleLife.cpp:1428-1446. It isn't mine to check. KiteFlyerArms' 60-degree arm clamp now rarely engages.

### LOW (mine, still not fixed) - LyudRestaurant.cpp:2137: TickGuests runs only with the camera within 80 m
- This is unchanged from round 3. A sip under way when the camera leaves holds the cup in the air until the camera comes back
  within 80 m. The guest is too far away to be seen.
