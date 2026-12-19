# anim-life-1212: hand-off for the Mac (compile + look)

Branch `anim-life-1212`, base `anim-check-1211` 47f5758f. Commits, oldest first:
fefafe47 (r1), 9c06055d (r2), 7af6b09e (r3), 7c7f1174 + db4f3336 (r4), a9a69d8d (perf2 merge), 18d7c9c6 (r5 review),
28d0b583 (r6), b480d551 (r7), then round 8 (small: keep_time 4 pi band phase, walrus fidgets off; it may be uncommitted
when you read this). Findings for each round are in this folder (`*.md`, one file per agent). Paths below are under
`unreal/Lyudmilovsk/Source/Lyudmilovsk`.

## (a) Summary

The whole branch was written in the cloud, and none of it has been compiled or seen. It touches 77 files (+5.7k lines).
- The body driver (LyudBodyAnim) has four new parts:
  - gesture hands move through springs with a 180 cm/s cap (they used to be low-passed to a third);
  - a back twist reaches over-the-shoulder looks up to 125 deg (SafeSetCSBoneTransforms);
  - a flipped head-yaw sign (`-HeadYaw`), also applied in BodyGestures::Apply;
  - idle fidgets by persona: 9 standing and 5 seated, under the cvar `lyud.Anim.Fidgets`, blocked while a hand holds
    something.
- PeopleLife:
  - holds every look each frame;
  - glances aim at the real head height;
  - forwards the fidget persona and the band's beat;
  - fixes HandsFull and the booth owner's 1200 s hold.
- Features:
  - restaurant guests: card, fork and cup eased into the hands, sips, the card put down and taken by the waiter, hands
    released on leaving or teleporting;
  - kite flyers and helpers hold the line or the kite;
  - station hall: seated talk pairs (mutual) and readers/eaters with their props;
  - booth owner: seated work transitions and cached clips;
  - dinghy: the crew on the jib sheet;
  - garden tools, counters, town talk and friends.
- No new clips: everything uses clips.json clips and procedural layers.
- Riskiest for the eye: **the head-yaw sign**. If round 2's reading is wrong, every look in town turns away.
  Check it first (item 1).

## (b) Compile first: the riskiest files

Build, then fix in this order. Most new engine code is in these files. Each was hand-checked by two or three agents for
-Wshadow, const, signatures and includes, but never by a compiler. tools/check_unity_names.py was clean at r7.

| File (+lines) | New code to look at if it fails |
|---|---|
| Private/People/LyudBodyAnim.cpp (+390), Public/People/LyudBodyAnim.h (+72) | `UpdateFidget` (~:1429): the lambda `FidgetHandHolds` with static FNames, `const FLyudGesturePose& GW = cond ? FidgetPose : GestureWant`, and `CVarLyudFidgets`. `UpdateGesture` (~:1547): spring + cap. `Procedural` back twist (~:690-703): `FBoneTransform` + `CS.SafeSetCSBoneTransforms(TConstArrayView<FBoneTransform>(&X,1))`; if FCSPose's API differs in 5.8, copy the fingertip call at ~:666. The header: inline `SetFidgetPersona(InNerve,...)`, `SetFidgetsOff` (r8), `TWeakObjectPtr<const USkeletalMesh> TempoMesh` (forward decl added r5). |
| Private/People/BodyGestures.cpp (+330), .h (+51) | `LyudGesture::EFidget` (14 + Num, used as an array bound by cast), `PickFidget/FidgetGap/FidgetLength/EvalFidget/FidgetForChild`, KeepTime `KeepPh = Seed % 1257u` (r8), Apply's signs (~:660-675). Engine-free: a stub harness compiled it with -Wshadow (var6). |
| Private/People/PeopleLife.cpp (+321), Public/People/PeopleLife.h (+56) | `ANpcBody::SetFidgetPersona` (~:3443) and its call (~:1429), `SetMannerBeat` / `MannerBeatPh` (~:1494, ~:3190: `FMath::Fmod` on doubles, `UE_DOUBLE_PI`), `HandsFull` (~:3636), the owner hold with `IsValid(Owner)` (~:1254, ~:2450), head bone by index for looks (7c7f1174), Walrus `SetFidgetsOff` (r8). Watch for a parameter named like an ANpcBody member (-Wshadow). |
| Private/Restaurant/LyudRestaurantGuests.cpp (+438), Public/Restaurant/LyudRestaurant.h (+34), LyudRestaurantWaiter.cpp (+56), LyudRestaurant.cpp | `ReleaseGuestHands(FProp&)` (:323), `GuestCardRest(int32) const` (:377), `LayGuestCardDown` (:391), new FProp fields (`CardHold`, `bCardPutDown`, `CardDown`, `LeaveWaits`, `HandW/HandWVel/bHandsSet`), `UPROPERTY TrayCard` in the waiter, `bRestWasNear`, the namespace `LyudRestGuests::` (CardTakeSeconds, SpawnStatic). A lambda capturing `[Best, Id]` with a RemoveAt outside the loop. |
| Private/Kite/LyudKite.cpp (+306), Public/Kite/LyudKite.h | `KiteFlyerArms` (:428), `KiteHelperArms` (:525): a function-local ring of 8 `TWeakObjectPtr<USkeletalMesh>` → bone index cache (`#include "Engine/SkeletalMesh.h"`), `GetBoneTransform(Index)`, ease-down on removal (~:2259). |
| Private/Transport/LyudStationHall.cpp (+188), .h | `DriveBody` (~:510-560): the lambda `HallNearestTalker` `[this]` returning `const FPerson*`, `SetTalkTurn`, `LookAtPoint`; SpawnPerson: `UPeopleLifeSubsystem::Get(GetWorld())->GetManners()->PersonaOf(Pid)` (it needs the PeopleManners include; check for a null subsystem or manners). |
| Private/BoothOwner.cpp (+114), Public/BoothOwner.h (+30) | `SetHourOver`, `HourToldAgo/HourUntoldTicks`, cached clip UPROPERTYs instead of LoadObject, slide/seat transitions in `Enter`. |
| Private/Sailing/LyudDinghyBuild.cpp, LyudDinghyCrew.cpp, LyudDinghyImpl.h | `FImpl::ApplyLod` (sheet visibility for non-cadet boats), `FImpl::CrewHands(D, Slot, Anim, BodyScale)` (:624), the jib clew math, the tail fist. Check that the Impl.h declarations match the definitions exactly. |
| Also: City/LyudCityThings.{h,cpp} (`TalkSpeakerBody` member, 4 now non-const funcs + forward decl of ANpcBody), CounterService, TownTalk, LyudFriendsTalk, LyudGarden (+85), PeopleSim (Start clears holds) | Usually a const mismatch between .h and .cpp. |

Then run the engine-free suites: `tools/mannersim/run.sh` and `tools/peoplesim/run.sh test`.

## (c) Visual checks (offscreen or PIE)

Tools that exist:
- `unreal/scripts/shoot_manners.sh` (`MANNERS=a,b`, extra commands with `MANNER_CMDS="c1;c2"`, out to Saved/MannerShots);
- `unreal/scripts/test_anim_layers.sh` (`LAYERS=manners,seats`, `LAYER_MANNERS=a,b`, `SEAT_EVERY`, `OUT=`);
- `unreal/scripts/shoot_motion.sh [tag]` (`SPOTS=`, `MOTION_CMDS=` for an A/B in one binary, `DPCVARS=`, `MOTION_FRAMES=`).

Console commands:
- `lyud.People.Manner <m|next|auto>`, `lyud.People.Who <key>`, `lyud.People.SkyShow [s] [aurora|rainbow|fireworks]`;
- `lyud.Face.Log 1` (each body's face, eyes and `head (X, Y)` once a second), `lyud.Face.EyeFix/EyeYaw/EyePitch`;
- `lyud.Anim.Probe N` (ANIMPROBE lines, `tools/anim_probe.py`), `lyud.Anim.Smooth`, `lyud.Anim.Fidgets`;
- `lyud.Transport.HallPeople`, `lyud.Kite.Town N`, `lyud.Restaurant.Sit`;
- `Dev.Tp <id>` (find ids with `Dev.TpList`) and `Dev.Do <action>` (find actions with `Dev.List`).

1. **Head-yaw sign (do this first).**
   - Set up: `lyud.Face.EyeFix 1; lyud.Face.EyeYaw 30` as a reference. The irises should go to *their* left (your
     right). Then `lyud.Face.EyeFix 0; lyud.Face.Log 1`. Stand 3-5 m in front of an idle person and step about 40 deg
     to their left.
   - Correct: the log shows `head (X>0, ...)`, and the head and eyes come **toward the camera** (eyes slightly ahead),
     then drift off after 2-6 s. From their right, X<0 and the head still turns to you.
   - Wrong: the head turns away while the logged sign is right.
   - Revert note (sign3.md, "How to verify"): the flip came in 9c06055d. It sits in LyudBodyAnim.cpp `Procedural`:
     - :699 the back twist uses `-ChestYaw`;
     - :717 `FQuat(UpVector, -YawSoFar)`;
     - :718 `FQuat(UpVector, -HeadYaw * N.Value)`.

     Set all three back to `+`.

     Round 3 (7af6b09e) made BodyGestures.cpp `Apply` agree (~:670-675: `-G.HeadYaw` about Z, `+SpineRoll` and
     `+HeadRoll` about Y). It also changed these call sites to match:
     - ScratchHead `HeadRoll`, PhoneCall, SkipStone `SpineRoll`, CarryBag;
     - the fidget Watch `MainSide*7`;
     - LyudYardGames.cpp:126.

     Revert those together, or the gestures turn the opposite way from the looks. The pitch was never flipped.
2. **Over-the-shoulder look (back twist).**
   - Set up: walk past a friend pair or a waver so that you are behind one of them when the goodbye comes.
   - Correct: the chest, shoulders and arms twist round, and the head ends over the shoulder facing you (up to about
     125 deg).
   - Wrong: the shoulders stay square while the chest skin twists, the nod tilts sideways, or the look stops at about
     88 deg.
3. **Gesture speed.**
   - Set up: `shoot_manners.sh` with `MANNERS=clap,wave,scratch_head,rub_hands,skip_stone` (check the names in
     docs/town_manners.md), or `lyud.People.Manner clap`.
   - Correct: the clapping hands meet, and a wave swings about ±6 cm.
   - Wrong: the hands never touch, or a wave barely moves. That means the old low-pass is still on.
   - A soft throw whip is known (LOW).
4. **Gesture signs.**
   - Set up: `lyud.People.Manner torch` at night, `check_watch`, `phone_call`, `lyud.People.SkyShow 60 fireworks`.
   - Correct: the head follows the torch hand, looks a little toward the watch, and leans to the phone. With a sky
     show, people face the show and the pointing arm and the head go the same way.
5. **Idle fidgets.**
   - Set up: a quiet street, `lyud.People.Manner auto`, and watch 3-4 idle people for 60 s (or shoot_motion `SPOTS=street`).
   - Correct, standing: every 8-25 s, a short (1-3 s) weight shift, glance, face touch, neck scratch, sleeve, collar,
     hands behind, or watch. No two people do it in step.
   - Correct, seated: a lean back or forward, hands on the knees, a glance, a stretch.
   - Correct, left-handers: the fidget is mirrored.
   - Wrong:
     - a hand pops at the start or the end;
     - a fidget plays during a manner, a talk, or a look at the hero;
     - an NPC handing the hero something brings it to the chin (the HandOff gap, rev7-fidget #1);
     - a seated person gets a standing fidget.
6. **Children.**
   - Set up: test_anim_layers.sh (it shoots the smallest person). Kids near the yard games.
   - Correct: no watch, collar, sleeve or hands-behind fidgets, and the hands are child-sized.
   - Wrong: a 2-6 cm hand jump outward when a fidget or manner ends (r7 #2).
7. **Walrus swimmers** (r8).
   - Set up: `Dev.Tp winter.ice_hole` in winter.
   - Correct: no hand comes out of the water to the face.
8. **Restaurant guests.**
   - Set up: `Dev.Do food.restaurant_open`, `Dev.Do food.restaurant_sit`. Watch one table from the order to the dish.
   - Correct:
     - the hands reach the card's edges on the table and lift it to a 45-deg read;
     - on ordering, it is lowered and laid flat, then the waiter lifts it onto the tray in an arc;
     - the fork goes to the hand and the cup tips to the lips and back;
     - no two guests bite in sync.
   - Wrong:
     - the card jumps or vanishes;
     - a hand closes on air;
     - an arm stays posed after `Dev.Tp` far away and back;
     - the arms snap to the walk on getting up;
     - a new guest takes the old one's half-eaten dish.
9. **Station hall.**
   - Set up: `Dev.Tp mayak_station` with `lyud.Transport.HallPeople 1`.
   - Correct:
     - seated pairs talk in turns, with heads to each other;
     - a third talker in a row sits quiet (not talking at someone's back);
     - readers and eaters stand with a cup, paper or spoon in a matching hand;
     - the barista nods.
   - Wrong: everyone seated sits idle, or one person talks to a person who is talking to someone else.
10. **Band.**
    - Set up: `Dev.Tp promenade.band`, `Dev.Do street.prom_band`.
    - Correct: the musicians nod and pat on the same beat, the back sway is in step too (r8), and the rests are
      personal.
    - Wrong: the nods are out of step, or the sways mirror each other.
11. **Kite.**
    - Set up: `Dev.Tp kite_beach`, `lyud.Kite.Town 3`, `Dev.Do kite.test`.
    - Correct: the flyer faces downwind with one fist on the line (right), the helper holds the kite by its sides, and
      the arms ease down when the flight ends.
    - Wrong: the arms drop in one frame, or a fist closes off the line.
12. **Booth owner.**
    - Set up: the shop window in his hours (`Dev.TpList | booth`). Open the shop and wait out his hour.
    - Correct: he stands up from the seat, walks to the window, and sits back down with no slide.
    - Wrong:
      - he vanishes at the window, or the chair body stands up at the same time;
      - a pop of up to 30 cm when his hour ends mid-stand;
      - he walks in place on the opening turn (known, LOW).
13. **Dinghy crew.**
    - Set up: `Dev.Tp sailing.school`, `Dev.Do sailing.fleet` / `sailing.lesson`.
    - Correct: a cadet crew holds the jib sheet with the tail in a closed fist, and the sheet shows only on cadet boats.
      Crews are out of step after a tack.
    - Wrong: the sheet flashes on other boats, or a fist closes on air.
14. **Counters, town talk, friends.**
    - Set up: a kiosk (`Dev.Tp city.p_kiosk1`), `Dev.Do friends.talk_nearest`.
    - Correct: the server and the talkers hold their look on each other the whole line.
    - Wrong: the head snaps back between lines (the look given only once).
15. **Smooth 0 path.**
    - Set up: repeat items 5 and 8 with `lyud.Anim.Smooth 0`.
    - Correct: everything snaps the old way, with no crash or stuck arm. The card is laid down at once on ordering.

## (d) Open items for owners (deduplicated)

| Sev | Where | What | Owner / suggestion |
|---|---|---|---|
| MED (verify) | LyudBodyAnim.cpp:699,717,718; BodyGestures Apply ~:670 | Head-yaw sign never seen in game | Mac: item 1; revert as above if wrong |
| LOW | LyudBodyAnim.cpp Procedural ~:670-680 | Breathing and motion lean set with plain SetComponentSpaceTransform on cached bones; the neck share doesn't reach the head under desk IK (sign3 #5, rev-anim #4) | Needs tuning by eye on the Mac |
| LOW | LyudBodyAnim.cpp UpdateLook ~:1516 | `bWide` stays on after an Attend expires off-range, so the next look starts with attention off for 3-8 s | By design, left |
| LOW | LyudBodyAnim gesture cap | 180 cm/s cap softens the throw whip (snowball, skip stone) | Raise the cap for throws if it reads weak |
| LOW | LyudYardGames.cpp:977 | Adults in yard games walk back at 160 cm/s, so the feet slide; kids jog (fine) | Scale by GetBodyScale |
| LOW | LyudYardGames | Hop/Jump lift the body with standing legs (no jump clip) | Needs a clip |
| LOW | BoothOwner.cpp WalkTo | Turns on the spot while the Walk loop plays; the walk gets the idle rate jitter | Play StandIdle during the turn, SetClipRate(WalkRate) |
| LOW | CounterService.cpp:258/288 | Hall servers (external bodies) never nod on open or change: ReactManner needs the life's own body | Hall owner: NodFor() on ANpcBody |
| LOW | CityThings Greet + TickShop | A counter's hello, then shop opened within 1.6 s: two nods | Accepted |
| LOW | LyudTransport cabins | Seated strangers in a cabin don't talk (no talk act) | Accepted |
| LOW | Restaurant waiter | The card's arc to the tray is not in his hand | Accepted, like the dishes |
| LOW | Restaurant getting up | The hands fade out over ~1 s while the body walks (the grip trails) | Accepted as an ease |
| LOW | `lyud.Restaurant 0` while posed | Tick returns early; hands not released | Dev only |
| LOW | Booth owner, shop screen | The shop screen isn't closed when he goes away (no owner notion in ULyudInventoryUI) | UI owner |
| LOW | LyudGarden / LyudTransport | Sync LoadObject per body spawn (prop meshes) | Use the life's prop prefetch |
| LOW | manners.json | Kvass seller in rain gets umbrella rows over serve; carry_bag / rake_leaves have several forced rows, only the first wins | Data owner, check ForcedFor |
| LOW | PeopleLife Drive ~4136 | `if (!bLookGiven) ClearLookCandidate()` is effectively dead (bLookGiven sticky) | Harmless |
| NOTE | any new feature | A socketed prop on a bare StandIdle/SitIdle: fidgets now auto-block on hand sockets, but set HandsPosed or a gesture anyway | Convention |
| NOTE | Fidget seed without a persona | Falls back to GetUniqueID (stable per session only) | Hall fillers only |

Closed in r6-r8, so don't reopen them:
- band beat (mod 4 pi);
- walrus fidgets;
- hall pairs made mutual;
- the hall's town persona;
- the persona on every drawn body;
- the menu card put down and lifted up;
- the teleport-out hand release;
- the new guest in the same seat;
- the city talk speaker global;
- the kite head bone by index;
- `IsValid(Owner)`;
- the owner hold of 1200 s.

## (e) Cvars to A/B

| Cvar | Default | A/B use |
|---|---|---|
| `lyud.Anim.Smooth 0` | 1 | Old snap path: springs, clip melts, gesture ease, card hold all off. Must not crash or leave a stuck arm. Compare `shoot_motion.sh base` vs `MOTION_CMDS="lyud.Anim.Smooth 0" shoot_motion.sh off`. |
| `lyud.Anim.Fidgets 0` | 1 | No idle fidgets. If something odd happens on idle people (hand pops, props at the chin), turn this off; if the oddity goes, it is UpdateFidget (LyudBodyAnim.cpp ~:1429). |
| `lyud.Face.EyeFix 1` + `lyud.Face.EyeYaw 30` | 0 | The eye reference for the yaw sign (item 1). |
| `lyud.Face.Log 1` | 0 | The `head (X, Y)` sign per body. |
| `lyud.Anim.Probe 12` | 0 | Feet, hips and facing numbers for foot slide and pops (`tools/anim_probe.py`). |
| `lyud.People.Manner <m>` / `auto` | auto | Forces one manner on everybody drawn (fidgets are then blocked). |
| `lyud.Transport.HallPeople 0/1` | 1 | Hall people off or on, to isolate the hall from the town. |
| `lyud.Kite.Town 0` | (n) | No town kites, to isolate the kite arms. |
