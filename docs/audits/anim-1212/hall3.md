# hall3: round 3 findings (station hall, counter service, yard games, diner, food, city things)

Not compiled (no engine here). Every edit was re-read against the declarations: ANpcBody::SetManner/Drive/GetBodyScale
(Public/People/PeopleLife.h), LyudPeople::EManner/EProp/MannerFromName (Private/People/PeopleManners.h), and the counter
service's new members. check_unity_names.py: 0 duplicates, 0 shadowed.

## HIGH - Private/Transport/LyudStationHall.cpp:422 (DriveBody), the seated clips at places with no seat: FIXED
- What the player sees:
  - The buffet barista (BaristaPose -> EHallPose::Work -> EPersonPose::Work at a standing counter, SeatHeight 0) typed in
    a squat. PeopleLife's Drive now turns that into a plain Stand (life2.md #4), so she stood idle while "working" with
    empty hands.
  - The same seated-clip defect, not reported before: every Read or Eat at a place with no seat played the *seated* Read
    or Eat clip at the clips' own seat height, sitting on nothing. Who it hit:
    - the barista "reading late" (BaristaPose Read);
    - the attendant's logbook (AttendantPose Read). halls.py gives the staff no chair;
    - riders at the `read` spot (75% Read);
    - riders at the rail in the rush (20% Read);
    - riders eating at the `table` standing spot (50% Eat).
    PoseAt only turned standing Sit into Stand.
- FIXED, mapped at the source. A new ALyudStationHall::DriveBody wraps all four of the hall's Drive calls (spawn, tick,
  arrival, walk). It sets the hands' manner every frame before Drive (Since from a per-person start, so the gestures run
  and are not frozen), as LyudGarden does. At SeatHeight <= 0:
  - Work becomes Stand with EManner::Serve and the cup: a mug held under the tap, filled and handed over the counter,
    phased per body by its seed.
  - Read becomes Stand with EManner::Newspaper. A child, or no paper mesh, gets Look instead.
  - Eat becomes Stand with EManner::Drink and the cup.
  - A missing cup mesh gives a plain Stand, never a mime with nothing in the hand.
  - The props are SM_Prop_cup and SM_Prop_newspaper, loaded once with the book and the spoon (new UPROPERTYs HallCup
    and HallPaper).
- Also: a passenger served at the counter (bServed) now carries the cup (Drink) as they walk off to a standing place and
  while they stand there. Before, the comment said "off with the cup" but their hands were empty.
- Also: while the counter service has this barista serving the hero (GetServerBody() == the body, and OpenCounter() ==
  this hall's CounterKey, which holds until 3 s after the shop shuts), a Read, Stand or Look pose becomes Work (Serve).
  Before, a barista reading the paper with both hands (TwoHands hold) could not do ULyudFoodSubsystem's ReachTo, so the
  goods popped onto the counter with no hand.
- StationLife.h's EHallPose comment says how the hall maps it. The model and the json are unchanged
  (station_life.py --check was not run: it rewrites the json and nothing there changed).

## MED - Private/People/CounterService.cpp:306, 336: station-hall servers never nod or point (review2.md LOW): FIXED
- Cause: Life->ReactManner needs the life's own body. A hall body (registered with RegisterBody) is drawn by the hall,
  and the life's body for that id is hidden, so nothing happened.
- FIXED:
  - New public ULyudCounterService::React(Pid, Body, Manner, Seconds). For a registered body it stores the manner and its
    time on the FExtra. Otherwise it goes to Life->ReactManner as before.
  - New ReactionOf(Body, Manner, Since, Left), which DriveBody asks every frame. While a reaction runs, DriveBody sets it
    with SetManner (Nod, or Point with its envelope in and out), with no prop. The hands' own manner then starts again
    and its prop fades back in.
  - The nod at shop open and the point at the change now use React.
  - The hand-over itself already worked on hall bodies (ULyudFoodSubsystem ReachTo, ULyudHandOff ShowChange/ReachToward
    act on any ANpcBody).
- The same bug in another owner's file, NOT FIXED (theirs):
  - Private/Transport/LyudFrontDoor.cpp:278 (BuyUsual: `Life->ReactManner(ServerPid, "point")` on the hall barista).
  - LyudFrontDoor.cpp:581 (the lost and found's "wave" from a hall rider).
  - Fix for both: `ULyudCounterService::Get(this)->React(Pid, Body, TEXT("point"), 1.5f)`. React is public now, and
    every hall body is registered.

## LOW - Private/People/LyudYardGames.cpp:964, walk back at 160 cm/s for grown-ups (review2.md LOW): FIXED
- BackCmS = 125 cm/s (the life's WalkSpeed 1.25 m/s) for a body with GetBodyScale() > 0.85, and 160 (a kid's trot) otherwise.
- The speed is used for the step, for the Drive speed (the gait's rate) and for the Back time budget.

## MED - Private/City/LyudCityThings.cpp:1237 (Greet): the counter hello came out of a still head: FIXED
- Before, Greet only said "counter_hello". TownTalk's greetings nod or wave, and this one didn't.
- FIXED: `People->ReactManner(Person, "nod", 1.6f)`. These are the life's own bodies, so ReactManner works. The local is
  now non-const. If the shop then opens, the counter service's nod just restarts it.

## MED (to verify, NOT FIXED: PeopleLife.cpp owner) - outside looks on the life's bodies are wiped each frame
- PeopleLife.cpp ~1484 (Present): any body without a manner look gets `Body->LookAtNothing()` every frame. That clears an
  outside LookAtPoint:
  - CounterService.cpp's look at the hero every 0.5 s while the shop is open;
  - LyudGarden.cpp's neighbour (not life-driven, so fine);
  - any feature that wants a town staff member to watch the hero.
- Depending on the tick order, the server at a town counter may never turn their head to the hero. Hall bodies are not
  affected: the hall never calls LookAtNothing.
- Suggested fix: let Present skip LookAtNothing while an outside look is still running (a `LookGivenUntil` set by
  LookAtPoint from outside the life). Or add `UPeopleLifeSubsystem::LookAtHero(Id, Seconds)` and have Present honour it,
  like St.LookAt == -1.
- The same applies to LyudCityThings' counter talk page (BeginTalk/ShowTalkAnswer): the staff member answering never
  looks at the hero or moves the mouth. There is no robust API for it until the above exists. NOT FIXED.

## Audit, nothing else to fix
- Private/Diner/LyudDiner.cpp: drives no NPC body. The hero sits through Hero->SitOn, and eating is ULyudBiteSubsystem's.
  One LOW perf note, not animation: SeatTaken (:1250) runs a TActorIterator<ANpcBody> for each seat, from SeatInView every
  frame while the hero is inside and within 1.3 m of a seat.
- Private/Food/LyudFood.cpp:477: the giver's ReachTo comes 0.45 s before the item appears, under the hand. That is fine.
  Hall baristas now keep a free hand for it (see above).
- Private/City/LyudCityThings.cpp:1358: the staff's ReachToward plus HandOff->NpcGives, gated at 2.6 m. That is fine.
- Round-1 diff (fefafe47): none of my files were touched. Round-2 diff (9c06055d) of LyudStationHall.cpp/.h and
  LyudYardGames.cpp was re-read: the includes (Engine/StaticMesh.h) are there, there are no shadowing names, and the
  logic is right.

## Files edited
- Private/Transport/LyudStationHall.cpp, Public/Transport/LyudStationHall.h
- Private/Transport/StationLife.h (comment only)
- Private/People/CounterService.cpp, Public/People/CounterService.h
- Private/People/LyudYardGames.cpp
- Private/City/LyudCityThings.cpp
