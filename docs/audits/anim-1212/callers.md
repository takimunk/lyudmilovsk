# callers: findings (feature code that asks bodies for animation) - final

Paths are under unreal/Lyudmilovsk/Source/Lyudmilovsk. Line numbers are after my edits. Nothing was compiled (there is no
Unreal here). tools/check_unity_names.py is clean (0 duplicates, 0 shadowed).

## Fixed in my files

### HIGH - Private/Garden/LyudGarden.cpp:472, 1558, TickNeighbourWork ~1586: the allotment neighbour pushes a snow scraper in summer
- Seen: Maarja stood at her bed walking in place (the Push clip at its 0.5 minimum rate, speed 0) with the winter's snow pusher
  (blade, pole, bar) in her hands, every weekday morning. On the frame she was made she also played one frame of SitDown
  (Transit 1, which means "sit down", not "snap").
- Cause: Drive(..., EPersonPose::Shovel, ...) every frame. Shovel is the snow-clearing pose: the Push clip plus PlacePusher.
- FIXED: a new ULyudGarden::TickNeighbourWork drives her in Stand and gives her real allotment manners through SetManner, the way
  the life does for its gardeners. It cycles dig (SM_Prop_spade), weed (empty hands), water (SM_Prop_watering_can) and weed
  again, 30-60 s each, with a 4-8 s breather between tasks. The order and lengths are seeded by the day. Since and Left are
  passed, so the gestures ease in and out. When the hero comes within 2.6 m she puts the work down (eased out over 0.6 s) and
  looks at him. If a tool mesh is missing, that task becomes weeding (no grip round nothing). The spawn frame is Stand with
  Transit 0. The tool meshes are cached in UPROPERTYs (Public/Garden/LyudGarden.h): FindObject first, LoadObject once per spawn.

### HIGH - Private/Restaurant/LyudRestaurantKitchen.cpp:263: the cook sits down on nothing at the stove and types
- Seen: while any order cooked, the cook dropped into the seated computer loops (PC_Type/Scroll/Read: seated clips) in front of the
  range, with the right hand IK'd onto the pan.
- Cause: EPersonPose::Work is the booth's and the clerk's seated desk (ANpcBody::Drive: SetComputer(WorkStyle) = "Office" PC
  loops). It is not "working on your feet".
- FIXED: Stand whether cooking or not. The pan hand IK is unchanged.

### MED - Private/Restaurant/LyudRestaurantKitchen.cpp:249: the cook at the back door talks non-stop
- Seen: for as long as the hero stood at the kitchen door with fish, the cook's mouth and talking hands went the whole time,
  whether he said anything or not.
- FIXED: Stand plus LookAtPoint at the hero. His lines still move the mouth through Chatter.

### HIGH - Private/Restaurant/LyudRestaurantWaiter.cpp:156 (TrayWorld): the tray floats ahead of the waiter's hands
- Seen: walking, the tray (and the dishes on it) ran ~20-30 cm ahead of the body, with the hands stretched after it. On a turn the
  tray swung round before the body did.
- Cause: the tray was placed from WaiterPos/WaiterYaw (the logic point). Under lyud.Anim.Smooth the body follows that point
  through a spring ~0.2 s behind and turns after it.
- FIXED: TrayWorld uses the shown body's actor location (XY) and facing (actor yaw + 90) when the body is shown. It falls back to
  the point when hidden. Every user (tray, dishes, bill folder, hand IK goals) follows, because all of them read TrayWorld.

### MED - Private/People/LyudFriends.cpp:1019: the tea host drops into the chair at the start of every tea
- Seen: when a tea began, the host stood in front of the chair for a frame and sank into the seat as the idle blended in.
- Cause: the spawn frame was Drive(Sit, Transit 1 = SitDown) and then Transit 0 the next frame.
- FIXED: seated from the first frame (Transit 0, snapped). The body is made already in the chair.

### MED - Private/People/LyudFriendsTalk.cpp:368 (TalkKeep): talking to the hero over the shoulder
- Seen: someone the hero stopped on the street to talk to stayed facing the way they were walking, with only the head turned
  (and limited), even when he stood behind them.
- Cause: HoldWalk stops them but keeps the walking yaw.
- FIXED: while held on the way (State Going, HoldFor > 0, no bike), their sim Yaw is set toward the hero every TalkKeep tick
  (0.25 s). The body turns to it smoothly (Drive's DampAngle). The route's next point turns them back once the hold ends. Seated
  people and people at an activity are not touched.

### MED - Private/People/TownTalk.cpp:1131 (TickExchange): two people in a spoken exchange never look at each other
- Seen: a bench pair, a customer and the seller, or two of a household exchanged lines with each looking straight ahead.
- FIXED: on each line, the speaker's head is pointed at the listener's head bone (for the line's read time) and the listener's at
  the speaker's (+0.4 s), through LookAtPoint.

### MED - Private/People/CounterTrade.cpp:276: selling the catch, the seller doesn't move
- Seen: Y sold the fish (or handed one in to be fried). The money changed and the seller stood exactly as before.
- FIXED: the counter's seller (the life's shown body) does ReachToward(hero, 1.2 s), palm up, taking it. No grip is used, because
  no fish mesh is shown in the hand.

### MED - Private/Transport/LyudTransport.cpp:956: cable car readers hold an invisible book
- Seen: riders with ECabinAct::Read played the Read clip with both hands shaped round nothing.
- Cause: only the town's life calls SetPoseProps. These bodies are the cabin's own and never got a book mesh.
- FIXED: SM_Prop_book is found once (UPROPERTY RiderBook, Public/Transport/LyudTransport.h) and SetPoseProps(book) is given to each
  rider body when it is made.

### MED - Private/Bikes/LyudBikeSubsystem.cpp:468 (PresentPerson): a body frozen in place
- Seen (edge case): when the person's bike actor is missing, or Ride.Act is None, the body stopped where it was in its last clip
  while the person moved on, then jumped.
- Cause: the life gives that frame's body to PresentPerson instead of Drive, and PresentPerson only let go of the bike.
- FIXED: an OnFoot fallback. It clears any stale manner (a manner not re-told keeps its gesture frozen at its last Since), traces
  the ground and drives Walk or Stand from the sim's speed and yaw.

### LOW - Private/Bikes/LyudBikeSubsystem.cpp:590, 631 (ANpcBody::DriveBike): cyclists never move their mouths
- Seen: a line said from the saddle (a greeting) showed the bubble with the mouth shut.
- Cause: DriveBike forced SetChatter(false). It also never advanced the body's Clock, so ChatterUntil, reach and variant timers
  froze on the bike.
- FIXED: Clock += DeltaTime in DriveBike, and SetChatter(Clock < ChatterUntil).

### MED - Private/BoothOwner.cpp:81, 94-112, 128, 247: the owner's walk slides, standing up and sitting down pop
- Seen: (1) he walks at 75 cm/s on the shared walk played at rate 1 (93 cm/s), so his feet slide. (2) At the end of standing up he
  jumps 18 cm back, and when sitting down he jumps 30 cm forward at the start and 12 cm back at the end. (3) Standing up and
  sitting down end by the level's own clip's length, not the length of the shared clip actually played.
- Cause: Play() substitutes the shared A_Human_StandUp/SitDown/Walk clips. Those stand-up/sit-down clips stand 30 cm in front of
  the chair's point. StandSpot used StandOffset 12, and SittingDown played the clip with the body still at StandSpot.
- FIXED: the walk is played at WalkSpeed/93 (clamped 0.4-1.6). PlayedLength holds the real clip length / rate, and AnimDone uses
  it. With the shared clips, StandSpot uses max(StandOffset, 30) and SittingDown puts the body at the seat point (SeatLocation,
  SeatYaw) before playing. Without the people's anim instance, the old path is unchanged.
- Note: if the level's instance sets StandOffset > 30, that value wins (the Max). The booth chair's height against the clips' 47 cm
  is not checked (this is not an ANpcBody, so there is no seat height parameter).

### LOW - Private/Railway/LyudTrainPassenger.cpp:601: the conductor looks over the seated hero's head
- FIXED: LookAtPoint(hero's view point) while he stands asking and saying the verdict. Talking gestures come with Chatter (the
  PeopleLife owner's Chatter-without-partner change). I tried the Talk pose and reverted it, because it moved the mouth for the
  whole 4.5 s answer window.

## Checked, no change needed
- Yard games (LyudYardGames.cpp DriveKid): Drive clears the manner gesture each frame and GestureOf is set after it, so there is no
  stuck gesture when a kid walks back. The gestures are seeded per kid (phase Ph), and the anim instance eases them in and out.
  Kids got FoldArms from the Stand/Look variants; this is now filtered in PlayVaried for BodyScale < 0.8 (PeopleLife owner).
  Not fixable here: Hop/Jump lift the whole body with standing legs, because there is no jump clip in clips.json.
- CounterService.cpp: the server's look at the hero, the nod on open, and the change shown through ULyudHandOff look right. The
  "point" manner when the change is put down is overridden on the reaching arm by ReachTo (harmless).
- Gift reach (LyudFriends.cpp ReachForGift) and the conductor's ticket reach plus HandOff look right.
- The cable car's first spawn Drive uses DeltaTime 0 with snap (fine). Window kids are Look standing (fine).
- TownChat.cpp, LyudTownDays.cpp, LyudStreetLife.cpp, Friends.cpp and YardGames.cpp ask no body for animation directly. Street
  life's animation is data (manners.json, below).

## For the owner of PeopleLife.cpp (not my file)

### HIGH - PeopleLife.cpp ANpcBody::Drive: anybody driven with bSnap=true and Pose Walk slides in the idle pose - already FIXED by its owner
- Seen: the train conductor (Private/Railway/LyudTrainPassenger.cpp, which must snap because the car moves under him) glided down
  the car standing still.
- Status: the working tree now has `GaitSpeed = bFeet ? (bSnap ? Speed : ...)`, which is the suggested fix. Nothing left on my
  side.

## For the owner of Private/Transport/LyudStationHall.cpp (not in my list)

### MED - LyudStationHall.cpp:390-391 (pose map) / the body spawns: hall readers and eaters hold nothing
- Hall people with EHallPose::Read / Eat play the Read/Eat clips, but nothing calls SetPoseProps on these bodies (grep: no
  SetPoseProps or SetManner in the file). The book and spoon are never shown, and the hands are shaped round nothing.
- Suggested fix: the same as the cable car (LyudTransport.cpp:944-956). Cache SM_Prop_book (and /Game/Food/Meshes/SM_Spoon) once
  in a UPROPERTY and call Body->SetPoseProps(Book, Spoon) right after Setup.

## For the owner of manners.json / PeopleManners (data, not my file)

### MED - Content/PeopleData/manners.json: the promenade band "plays" with folded arms
- band_play (band_square, staff, pose "stand") has no manner. The musicians stand in the stand idle (with FoldArms turns) while
  the band is "playing". This matters for the planned weekend fair and promenade evenings.
- Suggested: at least sway (and clap between pieces) for band_play, as band_listen has. Better, a held instrument prop (accordion
  or guitar: none in Props/ yet) with a playing gesture in BodyGestures.
- vend_kvass (the kvass seller, stand) has no manner either. That is fine for a seller, but a "drink"/cup idle or hands_hips
  would add life.
