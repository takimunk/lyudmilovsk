# rev-hall: round 5 review (station hall, front door, cabin riders, counter service and trade, friends, town talk, city things)

Scope: `git diff 47f5758f HEAD` of the files I own, checked as the compiler would and as a skeptical reviewer. Can't build
here. tools/check_unity_names.py after my edits: 0 duplicated names, 0 shadowed variables.

## Compile check (no errors found)
- LyudStationHall.h/.cpp DriveBody:
  - The declaration matches the definition.
  - The opaque `enum class EPersonPose : uint8;` matches PeopleLife.h:26.
  - The .cpp includes PeopleLife.h and `../People/PeopleManners.h` (the path resolves from Private/Transport).
  - EManner::Serve/Newspaper/Drink and EProp::Cup/Newspaper exist.
  - The SetManner, Drive and SetPoseProps argument lists match PeopleLife.h:548/569/578.
  - Only const methods are called on `const ULyudCounterService*`: GetServerBody, OpenCounter and ReactionOf.
  - Comparing AActor* to ANpcBody* is fine, because ANpcBody is a complete type there.
  - No local or parameter shares a name with a member.
- The UPROPERTY meshes (HallBook, HallSpoon, HallCup, HallPaper, RiderBook) are TObjectPtr<class UStaticMesh>.
  Engine/StaticMesh.h is included in both .cpp files.
- LyudFrontDoor.cpp:
  - It includes People/CounterService.h (line 25).
  - React(int32, AActor*, FName, float) matches the header.
- CounterService React/ReactionOf:
  - The signatures match.
  - MannerFromName(std::string) is called through TCHAR_TO_UTF8, and PeopleManners.h is included.
- CounterTrade:
  - `People && Valid ? Cast : nullptr` groups correctly.
  - GetShownBody(-1) is safe.
  - ReachToward(FVector, float) matches.
- TownTalk, LyudFriends and LyudCityThings (the ReactManner local made non-const): the signatures match.

## Logic
- OK: when the barista serves, Read, Stand and Look become Work and then Serve with the cup. This needs OpenCounter() ==
  CounterKey and the server to be this body.
- OK: Work holds until 3 s after the shop shuts, because Counter is reset only after HandoverFor. A town shop resets it
  at once, and an empty CounterKey never matches.
- OK: reactions expire (`Since >= ReactFor` returns false). When one ends, the hands' manner starts again from
  MannerFrom = Clock.
- OK: hall bodies are spawned and destroyed, never pooled. FPerson entries are new structs, so HallManner, MannerFrom and
  bServed start clean.

## MED - CounterService.cpp:315-324 (TickShop): the server's look at the hero, given every 0.5 s: FIXED
- What the player sees: while the shop is open, the server's head is on the hero for only one frame in every 0.5 s. A
  look candidate lasts one anim update (life4). It held only because Attend keeps bAttending and the camera is the
  default look within 6 m. A hall barista, or the hero standing off to one side, made it flicker or drift.
- FIXED: `LookAtPoint(Hero->EyeLocation(), 0.5)` is now given every frame while the shop is open.
  - LookClock and LookEvery are gone (the header member is removed too).
  - The DeltaTime parameter of TickShop is now unnamed in the .cpp.

## MED - TownTalk.cpp:1087-1112 (TickExchange): two people talking looked at each other once a line: FIXED
- What the player sees: the look was given only on the frame a line came up, so it held for one update. For the rest of
  the line each looked ahead again.
- FIXED: the look block now runs every frame while the exchange is active and the pair is still valid, before the
  `Clock < NextAt` return. Each head looks at the other's head (symmetrical, so the turn doesn't matter), with 0.5 s.
  - The head is found once per frame by bone index with GetBoneTransform(index), not by the name lookup twice.

## MED - LyudFriendsTalk.cpp:343-397 (TalkKeep): the friend's look at the hero was given 4 times a second: FIXED
- What the player sees: in a friend's talk the head was on the hero for one frame in four and wandered back between.
- FIXED: a new LyudFriendsTalkImpl::LookAtHero(Context, Person) (GetShownBody, no allocation) runs every frame that the
  throttled check skips. The 4 Hz path gives the look itself, and both use 0.5 s.
  - LyudFriends.cpp:1025: the tea host's look was already given every frame. OK.

## MED - LyudCityThings.cpp (BeginTalk / TickTalk / ShowTalkAnswer / EndTalk): the staff talk page: FIXED (hall3 NOT FIXED item)
- What the player sees: the staff member answering never turned to the hero and never moved their mouth.
- FIXED:
  - BeginTalk finds the speaker as TalkSpeaker does: the nearest staff on shift who is drawn, within 6 m of the counter.
    StaffOnShift allocates, but only once per talk.
  - TickTalk gives `LookAtPoint(Hero->EyeLocation(), 0.5)` every frame the talk is up.
  - ShowTalkAnswer gives `Chatter(2 s)` for each answer page.
  - EndTalk clears the speaker.
- The speaker is kept in a namespace-scope `LyudCityThingsImpl::GCityTalkSpeaker` (TWeakObjectPtr), because
  LyudCityThings.h isn't mine. One talk at a time, game thread only.
  - With two PIE worlds talking at once they would share it (harmless: weak pointer, Hidden check).
  - The owner of LyudCityThings.h may move it into a member next to TalkThing.

## LOW - CounterService.cpp:110-116 (RegisterBody): a re-registered body kept the last one's running nod: FIXED
- FIXED: ReactManner = 0 when an existing entry is registered again.

## LOW - LyudTransport.cpp:948 (DrawLifeRiders): a missing book was loaded again for every new rider: FIXED
- `if (!RiderBook)` tried LoadObject again each time a rider's body was made if the asset was missing. That is a
  synchronous failed load each time.
- FIXED: a bRiderBookLooked flag (LyudTransport.h) makes it look once, as the hall's bPosePropsLooked does.

## LOW - LyudStationHall.cpp DriveBody: `P.Role == TEXT("passenger")` built an FName per frame: FIXED
- The FName was built for each served passenger every frame (a name-table hash, not an allocation).
- FIXED: a function-local `static const FName HallPassengerRole`.

## LOW - NOT FIXED (by design): a town counter's hello, then the shop opened, nods twice
- LyudCityThings::Greet nods, and if the shop opens within 1.6 s, TickShop's React nod starts again.
- hall3 accepted this. The hall's own greeting (StationHall:1185) has no nod, so skipping the open nod after any
  NoteGreeted would lose the hall barista's only nod.

## Per-frame allocations in the diff
- None found after the fixes. DriveBody: ULyudCounterService::Get is a subsystem lookup per hall body. ReactionOf is a
  linear scan of Extras (about 10). Both are cheap.
- SetManner only calls SetStaticMesh when the mesh changes.
