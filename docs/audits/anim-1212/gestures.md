# gestures: findings (gesture layer + manner selection)

Owned: Private/People/BodyGestures.{h,cpp}, PeopleManners.{h,cpp}, Content/PeopleData/manners.json.
Geometry was checked against blender/humans/standin_rig.py (Guy_a's proportions: head joint 1.55 m, eyes ~8.5 cm ahead /
8.5 cm up of it, head 8.5 cm half-wide) and the comment in BodyGestures.cpp Smoke ("the mouth ~3 cm over the head joint,
~12 cm ahead"). A hand goal (Offset) is the point 4 cm up the fingers from the wrist, on the bone axis; the palm's skin
is ~1.5 cm off it; PlaceMannerProp puts a prop at wrist + 7 cm along the fingers + 2.5 cm out of the palm. Nothing here
could be compiled or looked at in the engine: the BodyGestures numbers need a look in `unreal/scripts/shoot_manners.sh`
(MANNERS=phone_call,photo,binoculars,yawn,clap,rub_hands,mop,drink).

mannersim (tools/mannersim, run with a locally rebuilt animal_world.bin, the committed one is an LFS pointer here):
all manner checks pass (1880 waves, 3657 goodbyes, 13093 glances, umbrellas 2568 / cover-head 1939 minutes in the
shower). One FAIL, "a grown-up goes out with the child who goes out to play (25 of 309)", is PeopleSim's, not the
manners' (see the end: same result with HEAD's PeopleManners.cpp + manners.json).

## FIXED

### HIGH - manners.json: in the rain, workers lose their tool (bag, broom, rake, suitcase, brush, rod)
- Seen: the postman on `post_round`, the milkman, the street sweeper, the leaf raker, a sanatorium arrival with a
  suitcase, the subbotnik painter, the angler: as soon as it rains their bag/broom/rake/suitcase/rod vanishes and they
  walk the round with an umbrella or an arm over the head (the sweeping gesture gone too). post_round, sweep_street,
  deliver_milk, take_laundry are `"rain": "ok"` activities: they go on in the rain by design.
- Cause: forced rows are taken first-that-fits (FManners::Update `Must`); umbrella / cover_head / hug_self (rain) were the
  first three rows.
- Fix: the 14 work/tool forced rows (fish, paint island, post_round, mop_floor, night_watch, san suitcase/bag, the
  broom/rake/mop rows, deliver_milk/laundry, subbotnik paint) moved above the three rain rows. RowOf (first row per
  manner, used by React/Forced) is unchanged for every manner. The ship's rows (`"from": "cruise_people"`, re-inserted
  by tools/ship/cruise_people.py) are left as they are: see NOT FIXED.

### MED - manners.json: grannies read the newspaper on the yard bench in the dark
- Seen: `granny_bench` runs 9:30-20:00 with no daylight condition; after ~17:00 in late autumn a granny holds the paper
  up before her face in the dark.
- Fix: the granny_bench newspaper row has `"sun_up": 1` (as the reader habit's row already had). Knitting stays (by feel,
  under the yard lamp).

### HIGH - PeopleManners.cpp Passing (~1306): a friend answers a wave while asleep, at the piano, with their back turned, in the same frame
- Seen: somebody dozing on a bench (Doze) wakes and waves the instant a friend passes; a pianist / domino player / weeder
  / sailing pupil (a clip manner) drops it to wave; a seated or walking friend with the waver behind them waves at
  nothing (the look is dropped past 70 degrees, LyudBodyAnim UpdateLook); both raise their hands on the very same frame.
- Fix: B answers only if not busy (Doze, Piano, Dominoes, SkipStone, Weed, any sail clip manner, any forced row) and B
  looks at A (B's look is only set if A is within 70 degrees of B's facing, or B stands (Stand/Look) and then turns round
  to A (`bTurn`, past 60 degrees)); a dozer doesn't even look. The answer starts a beat later (0.35-0.85 s, React with a
  future clock: Eval gets T < 0 and the envelope is 0 until then).

### MED - BodyGestures.cpp Clap (327): the hands go through each other on every clap
- Cause: main hand out C, other C-2, C in 0..7: the hands' middles were 2C-2 cm apart (-2..12), i.e. 5 cm through each
  other for a third of each clap.
- Fix: main 1.6+C, other 1.6+0.6C: 3.2 cm apart at the clap (palm to palm), 14 at the widest; the main hand claps into
  the other.

### LOW - RubHands (285): palms 1 cm into each other
- Fix: 1.6 cm out each instead of 1 (palm to palm).

### HIGH - Mop (525): the two hands on the mop/broom/rake cross through each other
- Seen: the cleaner, the yard keeper, the leaf raker: every other sweep the low hand crosses to the other side past the
  high one, the forearms through each other.
- Cause: both hands' "out" grew with Sw (3+18Sw, 5+10Sw), but "out" is mirrored per side, so the hands moved in opposite
  world directions (at Sw=-1 the left hand was 20 cm right of the right hand). The back's roll wasn't mirrored for the
  left-handed either.
- Fix: main 4+6Sw, other 2-16Sw (both go the same way, the low hand further); SpineRoll = MainSide*4*Sw.

### HIGH - PhoneCall (357): the phone sits inside the head
- Cause: hand's middle 9.5 cm out from the head's joint; the phone lies ~3.3 cm in from it (on the palm) -> ~6.2 cm out,
  its far face ~5.8, the head ~8 cm half-wide at that height: ~2 cm of phone in the skull, the screen hidden.
- Fix: 12 cm out (the phone's middle ~8.7, at the ear).

### MED - Photo (382): the camera held at the forehead, the viewfinder 7-8 cm over the eyes
- Cause: hands 9 up / 15 ahead of the head's joint: the camera's middle ~12 up; its eyepiece (props.py: on the top hump,
  +5 cm) at ~16-17 up, the eyes at ~9.
- Fix: hands {7.5, 12, 1.5}: the camera's middle ~4.5 up / 13 ahead, the eyepiece at the eye, the back a finger off.

### MED - Binoculars (415): the eyepieces 1.5-3.5 cm inside the face, over the brows
- Cause: the glasses' middle ~12.6 ahead / 12.9 up; the eyepieces (props.py: +5.85 cm toward the face) end at ~7 ahead.
- Fix: hands {6.5, 17, 6.5}: the eyepieces end ~11.8 ahead at eye height.

### LOW - Yawn (252), Smoke at the mouth (366): the hand 1-2 cm into the lips
- Fix: 11.5 -> 13.5 (yawn) and 12.5 -> 13.5 (smoke) cm ahead: the palm's skin on the lips (~12), not in them.

### LOW - Drink (441): fingers closed through the cup
- Cause: the same 0.85 curl for a 7 cm cup and a 3.5 cm cone (props.py).
- Fix: Curl 0.6 for the cup, 0.85 for the cone.

## NOT FIXED (other owners)

### HIGH - LyudBodyAnim.cpp UpdateGesture (~1332, the `G = Min(1, Dt*7)` easing of Offset/Fingers/Palm): every fast gesture is low-passed to a third
- Seen: claps whose hands never meet (amplitude cut to ~0.32: 3.5+-3.5 cm becomes 3.5+-1.1), a wave that barely moves
  (+-6 cm -> +-2.8 cm, lagging), head-scratch and hand-rub rubbing invisible (x0.3-0.45), the stone skip's whip and the
  domino slap sluggish. Nods (head pitch, K = Dt*5) at ~0.58.
- Cause: a first-order ease with tau ~0.14 s on the goal itself; at 13-21 rad/s that is 1/sqrt(1+(w tau)^2) = 0.3-0.5.
  It is there for goal jumps (a hand thrown across), but it filters continuous motion too.
- Suggested fix (owner of LyudBodyAnim.cpp): rate-limit instead of low-pass: move N.Offset toward W.Offset by at most
  `MaxCmPerS * Dt` (e.g. 180 cm/s: a clap peaks at ~75, a wave ~80, a jump of 30 cm still takes ~0.17 s), i.e.
  `const FVector D = W.Offset - N.Offset; N.Offset += D.GetClampedToMaxSize(180.f * Dt);` and the same for Fingers/Palm
  as angles (e.g. 720 deg/s). Keep the anchor-change path as it is. After that, BodyGestures' clap geometry above is what
  the player sees (it was written for it).

### HIGH - LyudBodyAnim.cpp UpdateLook (~1407): a given look target past 70 degrees is dropped, so over-the-shoulder goodbyes face nothing
- Seen: Passing's goodbye (A has just left B, B behind A: by construction > 65 degrees off) waves/nods forward with the
  head straight; 3657 such goodbyes a day in mannersim, nearly all at a friend behind the back.
- Suggested fix: when Attend() was called for the candidate (an explicit look, not the camera), accept |Yaw| < 130 and
  give the extra to the spine (spine_03 a share of the yaw past the head's 35 + eyes' 28). Alternatively PeopleManners
  could drop goodbyes past ~100 degrees, but then the goodbye count collapses; better to make the look reach.

### MED - PeopleLife.cpp ~1428: glances/answers aim at 150 cm over the person, whatever their size and pose
- Seen: people look over a child's head and over a seated friend's head (eyes ~115 cm seated, ~100 for a child).
- Suggested fix: use the person's shown body: `Body->GetBodyScale()` (or the target ANpcBody's head socket when drawn),
  e.g. `FVector(0, 0, (IsSeated(P.Pose) ? 115.f : 150.f) * Scale)`.

### MED - PeopleLife.cpp SetManner/PlaceMannerProp (~3016, 3224): a left-handed dog walker carries the prop in the leash hand
- Seen: LyudPets.cpp:422 holds the leash in the LEFT fist (HoldInFist(0)); a left-hander's manner prop (umbrella, phone,
  ice cream, bag) goes to the same hand (bMannerLeft), and the gesture drags the leash hand up to the ear.
- Suggested fix: while a hand holds something in its fist (ULyudBodyAnimInstance would need a getter, `IsHolding(Side)`
  = Clock < FistUntil[Side]), ANpcBody::DriveManner sets bMannerLeft to the other hand for the gesture and the prop.

### MED - the sky shows (PointSky, LookSky, Photo at a show): everybody points/looks up straight ahead of themselves
- Seen: a crowd at fireworks or the northern lights points every which way (each at their own facing), not at the show.
- Cause: FMannerNow.SkyShow has a strength, no direction; BodyGestures' PointSky is fixed forward-up-out.
- Suggested fix (UPeopleLifeSubsystem::SetSkyShow owner + me next time): give the show a world yaw (fireworks over the
  bay, aurora north, rainbow opposite the sun), set `bTurn`-like body turning toward it for Stand/Look, or pass the yaw
  into LyudGesture::FBody so PointSky/LookSky turn the head/arm by (show yaw - body yaw) clamped to +-60.

### LOW - tools/ship/cruise_people.py MANNER_ROWS: the bosun's night-round torch and boarding suitcases lose to the umbrella in rain
- Same as the town's HIGH above; the ship rows are appended after the rain rows by the tool. Suggested: insert the
  forced prop rows (`torch` ship_bosun_round, `carry_bag` suitcase rows) before the `umbrella` row instead.

### NOTE - PeopleSim (tools/mannersim): "a grown-up goes out with the child who goes out to play" FAILs (25 of 309)
- Same result with HEAD's PeopleManners.cpp and manners.json (baseline run: the same single FAIL, 25 of 309); not a
  manners defect. Baseline vs now: waves counted 2920 -> 1880 (answers now only from those who see the waver and are
  free, and a delayed answer isn't counted by mannersim's `Start == Clock`), goodbyes 3373 -> 3657, glances 13164 ->
  13093, umbrella-minutes 2644 -> 2568, cover-head 1943 -> 1939.

## Looked at, fine
- Envelopes: every timed gesture fades in/out by its Left; forced ones (Left < 0) end through the anim instance's weight
  ease (~0.6 s) when the row stops fitting; React manners run out by themselves; Release ends on the body's loss. No
  gesture can stay stuck.
- Left-handedness: M/O hands, MainSide on head yaw/roll and the bag's lean are mirrored (Mop's roll was the one miss).
  CheckWatch uses the other wrist for both. The yacht school's clip manners force the right hand (PeopleLife).
- Phase variety: Ph from the body's seed in every periodic gesture (clap, sway, smoke, drink, knit, paint, mop, piano,
  doze...); first picks spread over 2-12 s (Bind), checks every 0.8-1.2 s per person. Thunder's hug_self is a startle
  (simultaneous on purpose, random lengths).
- Kids/old: phone (14+), check_watch (14+), fold_arms (10+), hands_hips (14+), smoke (adult habit, mannersim: none under
  18), newspaper (reader 25+), knit (adult women 50+); skip_stones' activity ages 6-70.
- Seated: every seated-capable gesture either anchors to the head or shifts with Sit (CheckWatch, HugSelf, PhoneScroll,
  Smoke, Drink, Newspaper, Umbrella).
- Head-anchored goals follow the look's head turn (Procedural runs before LyudGesture::Apply).
