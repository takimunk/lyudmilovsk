# The weekend fair on the promenade

A small travelling fair stands on the promenade's middle lane from Friday evening to Sunday night: five tents, a ticket
booth, a chain swing, swing boats, tin can alley, a wheel of luck, a hoopla, a barrel organ, a long table by the tea tent,
a painted photo board with holes for faces, and strings of coloured bulbs between poles and two arches. Residents put it up, work in it and come to it; the hero buys, plays and rides. On weekdays there is
nothing there.

Everything is generated: `python3 tools/town/weekend_fair.py` (idempotent, `--check`; `tools/town/town_life.py` calls it
with the other add-ons) writes

| File | What |
|---|---|
| `Content/City/funfair.json` | the game's file: props, rides, garlands, lights, music |
| `Content/PeopleData/town_places.json` | 17 places `P-WFAIR*` (the long table `P-WFAIR-TABLE` for a friend only), `P-RIDE-CAROUSEL`, `P-RIDE-WHEEL` |
| `Content/PeopleData/activities.json` | 19 rows `wfair_*`, `fair_ride_*` (four `wfair_with*` only by the game's order) |
| `Content/PeopleData/townsfolk.json` | 12 residents get a weekend job at the fair (duties Fri 17-20, Sat, Sun) |
| `Content/PeopleData/manners.json` | what the twelve do with their hands at work (rows marked `"from": "weekend_fair"`) |
| `tools/city/extra_places.json` | the plots of the city things (tents, games, the table, gates, the poster, the look-out) |
| `Content/Dev/teleports/wfair.json` | developer mode's points |

The things, shops, quest and words are `tools/city/content/x_wfair.json` and `tools/city/content/strings/x_wfair.json`
(`python3 tools/city/interiors.py` after an edit).

## When

The street's conditions (`Private/People/StreetLifeModel.h`, `tools/streetsim`):

| Condition | When |
|---|---|
| `wfair_setup` | Friday 17:00-20:00: the crew carries poles and canvas |
| `wfair_out` | Friday 17:00 to Sunday 22:30: the fair stands (the actor is shown, its plots exist) |
| `wfair_open` | Saturday 10-22, Sunday 10-21, not while a shower lasts: tents trade, rides run, the organ plays |
| `wfair_eve` | open and later than 45 minutes before sunset: the bulbs and the rides' lamps fade up, warm lights before the tents, the evening tune |
| `wfair_fireworks` | Sunday 20:45-20:52, the fair open that day, no holiday on, the sky fit for it (below): the closing firework |
| `fair_rides` | the old fair's carousel and wheel (their own hours; residents ride by the same condition) |

Try it: `lyud.City.Weekday sat`, or `lyud.Street.Force wfair_out 1` + `wfair_open 1` (+ `wfair_eve 1`), or developer
mode's actions `wfair.open`, `wfair.evening`, `wfair.fireworks`, `wfair.ticket` and the teleports of group `wfair`.
`lyud.Funfair.Info` prints the state; `lyud.Funfair.Ride P-WFAIR-CHAIN/chain_gate` asks for a go; `lyud.Funfair 0`
before the level opens leaves the fair out.

## The lane

Frame: `K0 = (170.46, 1217.9)`, a metres north along the kerb, i metres inland. Tents at i 9.6 facing inland (a -40 candy
apples, -20 candy floss, 0 tea and bagels, 20 sweets, 40 balloons and toys), the hoopla at a -57 on the same side, a long
table with two benches at a 5 beside the tea tent; across the lane the cash booth with the poster, tin can alley, the organ,
the wheel of luck; behind them the chain swing and the boats. Poles every 20 m on both sides carry
27 strings (about 780 bulbs).

Each tent has a seller (a resident with a weekend job), a counter with a queue of three (docs/counters.md) and a shop.

| Thing | Act | What |
|---|---|---|
| `P-WFAIR-<tent>/<tent>_counter` | `buy_wfair_*` | the tent's shop while its seller is there |
| `P-WFAIR-APPLE/apple_watch`, `P-WFAIR-COTTON/cotton_watch` | `wf_apple_watch`, `wf_cotton_watch` | free, 3 min, the seller on shift: apples dipped in the caramel pan, floss spun on the drum; lines by day, under the bulbs, in the rain, on wet ground; stamps `wfair/caramel`, `wfair/floss` |
| `P-WFAIR-CANS/cans_shelf` | `wf_cans` | 3 ₽, aim: 3 balls, 4 points, a rooster lollipop, 4 a day |
| `P-WFAIR-LUCK/luck_wheel` | `wf_luck` | 2 ₽, aim: one spin, a bag of fruit drops (`candy`), 3 a day |
| `P-WFAIR-RINGS/rings_counter` | `wf_rings` | 3 ₽, aim: 5 rings, 6 points (faster, narrower than the cans), a pinwheel, 3 a day; its own barker |
| `P-WFAIR-TABLE/table_town`, `table_sea` | `wf_table` | sit 10 min at the long table (eat what you bought from the pocket); lines by day, evening, Sunday's last evening, wet benches. Of the residents only a friend with him sits there ("With a friend") |
| `P-WFAIR-ORGAN/organ_box` | `wf_organ` | 1 ₽ in the hat, 4 min |
| `P-WFAIR-LOOK/wfair_view` | `wf_view` | the lights from the kerb (any hour) |
| `P-WFAIR-PHOTO/photo_board` | `wf_photo_board` | the photo board: with your own camera a passer-by takes you, your face in a hole ("Photographs" below) |
The goods are items with icons: `candy_apple`, `candy_apple_nut`, `lollipop_rooster`, `sugar_nuts`, `fair_pryanik`,
`balloon`, `toy_pinwheel`, `paper_lantern`, `fair_ticket` (icon sheet `design/icons_wfair/sheet_1.json`, cut on the Mac
by `tools/icons_from_sheets.py`).

## In the hand

The fair's things are held by their handle (`Private/City/LyudFairGoods.cpp`: looks `Stick`, `Lolly`, `PaperCone`,
`Balloon`, `Pinwheel`, `Lantern` of `ELyudItemLook`, built from the engine's shapes in the item's tint by
`ALyudGoodsItem::Init`), so the counter's hand-over, the hand and the pocket all show the same thing. Each is built round
what the fist closes on (the actor's origin, +Z up the stick or string): `ALyudGoodsItem::SetGrip` gives the hand that
capsule (the reach aims at it, `FLyudHandThing::Shape` closes the fingers on it, not round the apple), and the palm holds
it across, the thing out of the thumb's side: carried thumb up, the palm to the middle, as the kite's line (`Fist`,
`ThumbUp`).

| Item | Look | In the hand |
|---|---|---|
| `candy_apple`, `candy_apple_nut` | an apple in red caramel with a set pool round its foot (the nut one: a band of crushed nuts) on a birch stick | eaten as any food (LMB bite, hold eat on, `food_bite_crisp` / `crunch`); the bites eat the apple down toward the stick, the stick stays (`ALyudGoodsItem::SetLeft`); at the mouth the fist turns in, the apple's side to the lips |
| `candy_floss` | three pink soft balls run together on a paper stick | the same, `soft` |
| `lollipop_rooster`, `lollipop` | a flat amber rooster (body, head, comb, beak, tail) / a round sweet with a lighter swirl, on a thin white stick, its face ahead | bitten at its edge, `crunch` |
| `sugar_nuts` | a newsprint cone, point down, a heap of glazed nuts over its rim | held round the cone's narrow end; the heap sinks as it is eaten; rustles out of the pocket |
| `fair_pryanik` | the flat look with its icon on the face (as the gingerbread) | across the palm, `chewy`, wrapped |
| `balloon` | 28 cm balloon, knot, 70 cm string, a loop round the fingers | a hand thing (diary: "Hold in hand"): low at the side, the balloon above the view; LMB tugs the string |
| `toy_pinwheel` | four twisted paper blades on a pin through a stick, facing ahead | before the chest, the wheel at the bottom of the view; LMB blows on it (`smoke_exhale`), held on keeps blowing |
| `paper_lantern` | a ribbed paper ball with red caps on a wire bail | held up before the chest, the lantern under the fist; LMB lifts it before the face |
| `fair_ticket` | the flat card | stays in the pocket (the gate takes it) |

The toys (`ULyudFairToys`, `Private/City/LyudFairToys.cpp`) come into the hand through `ULyudHandUse` as the food does:
Q puts one away, the diary or another move of the hand puts it back in the pocket, nothing is used up. They move by
themselves (`ULyudFairToyMotion`, ticking after the animation): the balloon's string is turned up in the world whatever the
hand does and trails as a damped spring pulled by the air it moves through (the local wind, `GetLocalWind` four times a
second, less its own motion) and pushed back by the hand's acceleration, plus two slow closed-form sways and a turn on its
string; the lantern hangs as a short pendulum (its own frequency, sqrt(g/L)) and after sunset (the sun under 3 degrees, over
~6 degrees of it) fades up a glow shell (`M_TR_Glow`) and a 70 lm shadowless light; the pinwheel turns with the air along
its axle (all of it) and across it (a third), up to 40 rad/s, plus a puff when blown on.

Residents who bought at a tent (`wfair_buy`) walk off for ten minutes with a candy apple: manners.json row `ice_cream`
with `"prop": "candy_apple"` (`blender/humans/props.py candy_apple`, `EProp::CandyApple`, the last free bit of
`PropsReady`); until its mesh is imported the row is skipped and they walk empty-handed.

Try it: `lyud.Food.Hold candy_apple` (or any of them: a toy goes in the hand the same way), `lyud.Goods.Show balloon 120`.

## The rides

One clock for everybody: a ride's angle is a closed-form function of the game's seconds
(`Private/City/FunfairModel.h`, `tools/funfairsim`), and the people's simulation counts the same seconds
(activities.json `"cycle": [run, stand, offset]`, `FSlot::Seat`), so residents wait at the gate while a ride turns, sit
down while it stands and are carried by the same transforms the meshes get (`UPeopleLifeSubsystem::SetSeatCarrier`).
A clock moved by hand leaves nothing out of step.

| Ride | Go | The hero |
|---|---|---|
| chain swing | 16 turns in 110 s, 70 s standing; chairs fly out by the real angle for the speed, trail back while it speeds up and swing ahead while it slows, sway a little at cruise; the crown rises 1.5 m | a ticket; seat 0 |
| swing boats | 100 s, 50 s standing; the town's boats rock under an envelope, each go to its own height (62-100% of the swing) | a ticket; boat 0 is his own pendulum: W/S pump it, the bell rings at 58 degrees |
| carousel (old fair) | 10 turns in 150 s, 90 s standing | 3 roubles at the gate |
| Ferris wheel (old fair) | one turn in 150 s, 90 s standing | 5 roubles; the gondola at the platform |

The chairs' trail (`ChainTrailRad`): a chair pulled round by its chain hangs back by atan(a_t / g), a_t the tangential
acceleration at its radius, while the crown speeds up, and ahead while it slows; it gets there as a damped pendulum would
(a step response at each corner of the speed's trapezoid, ζ 0.22), and what is left at the run's end dies within 4 s of the
stand. With 16 turns and a 15 s ramp that is about 1.4 degrees, a ring of overshoot at each corner; at cruise each chair
also sways about a degree at its own period. The boats' height per go (`BoatGoShare`) is drawn from the go's number and the
boat. All of it is a function of the second alone: `SeatOf` feeds the meshes, the residents and the hero's seat.

Riders lean with the ride: a seat's transform carries its whole rotation (the chain's fly-out and trail, the boat's swing).
Residents get it through `ANpcBody::TiltNextDrive` (the seat-carrier path in `UPeopleLifeSubsystem::Present` only): the
seated body is turned about the seat's top, so the hips stay on it. The hero's seat frame (`PlaceHeroSeat`) leans as well and
`AHeroCharacter::SetSeatTilt` keeps the body rigid in it; his view takes only 30% of the lean (`lyud.Funfair.ViewTilt`,
0..1): a horizon rolled the whole 27 degrees of a chair or the 60 of a boat is hard on the stomach, a third still feels the
ride, and the eyes (the head's bones) go round and up with the body anyway.

The hero boards with E at a gate while the ride stands (otherwise a toast says how long), sits until the go is over
(Space lets him off only while it stands; off before the start gives the fare back; a game saved aboard loads with him
ashore by the gate and, when his go had not begun yet, the fare given back: the save's record `Funfair`, read after the
pocket is restored, while the running game is left as it was) and gets the stamp
`wfair_rides/<ride>` for a whole go. Collections `wfair` (the tents, the games, the caramel and the floss watched, the lights,
the closing firework: 13 pieces) and `wfair_rides`; quest `wfair_weekend`.

Engine: `ALyudFunfair` (the lane's actor: props as static instances, bulbs as instances in two materials, moving parts out
of Lumen and shadowless, a frame-rate tick only while a ride turns within 350 m or the hero is aboard),
`ULyudFunfairSubsystem` (spawns it in Lvl_Scene01, takes the acts with `"open": "ride"`), `ALyudFairRides` (the old rides on the
same clock), meshes `Private/City/CityKitFair.cpp`.

## With a friend

A friend (docs/friends.md, level 3 and up) can ask the hero to the fair: one friend a fortnight, by letter on Wednesday or
Thursday morning, for Saturday or Sunday, by day (12-15) or in the evening (Saturday 20:00, Sunday 19:00), never in a week
of their family's outing, and only a friend the town's life has who works no weekend (the crew are at work). The rules are
`LyudFriends::FModel` (`Step`, `FairNow`, `Fair`, saved with the bond); the game side is `ULyudFriends::TickFair`
(`Private/People/LyudFriendsFair.cpp`), once a second:

| When | What the friend does |
|---|---|
| the hour comes (from half an hour before to two and a half after), the fair open | a toast says they are waiting; they stand on the lane by the cash booth (a friend spot) |
| he comes within 6 m | they wave and meet him (`on = friend_fair_meet`: by day, in the evening, a child's); the bond grows 12, as at an outing; the diary's note (day or evening); the «Люди» page counts the fairs |
| he walks the lane | they keep to his side: sent to the friend spot nearest him (17 along the lane beside the stand spots) whenever he has walked on 3 m and they are 3.5 m off; a word now and then (`friend_fair_walk`, under the bulbs too) |
| the bulbs come on (`wfair_eve`) | once: `friend_fair_lights` |
| he stands at the chain swing's or the boats' gate (1.8 m) or is aboard | they take the next seat: seat 1, the chair next to his seat 0 / the place across his boat (`friend_seat` slots, only theirs) and say so (`friend_fair_chain`, `friend_fair_boats`); they board only while the ride stands (else they wait at the gate with him), the ride carries them through its seat carrier as any rider |
| he is off | once they are off their seat (never off a turning ride): `friend_fair_rode`, back to his side |
| he wins at the hoopla, the cans or the wheel | `friend_fair_win` (ULyudQuests::Notify's `win` passed to `ULyudFriends::OnGameEvent`) |
| he sits at the long table | they sit beside him on his bench (`UPeopleLifeSubsystem::SitBeside`, `wfair_with_table`), a candy apple in hand (manners row), give him one (once, into the pocket) and say a word (`friend_fair_table`) |
| the hour is over, the fair shuts | `friend_fair_bye` if he is near; 150 m away from him they stay on (a toast); their order runs out within minutes |

The people's side is data (`tools/town/weekend_fair.py`): friend spots (kind `friend_spot`) on the lane and one by the cash
booth, seat 1 of the chain swing and of the hero's boat as `friend_seat`, the long table's four `table_seat`s, and four
activities nobody chooses ("free": 0): `wfair_with`, `wfair_with_chain` and `wfair_with_boats` (the rides' cycles),
`wfair_with_table`. The game orders them (`UPeopleLifeSubsystem::Order`, and `OrderNear`: the fitting slot nearest a point,
`FWorld::Order`'s `Near`). The town's chain swing riders use seats 2-11 now. The bench friend (docs/friends.md) does not come
while the fair's friend is with him. Their words: `tools/barks/lines/13_friends.txt` (`on = friend_fair_*`, ru/en/ja);
the letters, toasts and the diary: `tools/friends/content.py` (`friends.fair.*`).

Try it: `lyud.Friends.Befriend <key>`, then `lyud.Friends.Fair [key]` (or developer mode's `friends.fair_now`) with the fair
open (`wfair.open`), and go to the cash booth (teleport `wfair.cash`).

## The evening

When `wfair_eve` comes on, the fair lights up over ~20 real seconds (and goes down as slowly at closing): the strings'
bulbs, the props' and the rides' lamps and the six warm lights all follow one fade (`ALyudFunfair::StepGlow`). The bulbs
glow in their own four colours (`FSkin::GlowTint`, UV2.y of M_CityProp: warm white, red, yellow, blue); the two halves of
every string breathe in turn (a 4.2 s swell between 0.44 and 1.0 of full glow), and when a ride's bell rings they run a
quick chase for 2.4 s. The chain swing's crown carries a row of bulbs up every seam of its canopy and a ring round the rim
(they turn with it), the swing boats' A-frames a row down every leg; these are glass in the kit meshes (no lights of
their own) and glow steadily. Cost: three scalar sets every 0.15 s while the camera is within 350 m, none farther; the
warm lights' intensity changes only during the fade. The six warm lights (2600 lm, 12 m, shadowless) stand before the
five tents' counters, where the queues and the goods are, and before the cash booth; they used to hang over the lane's
middle between the tents and lit the counters from 11 m at a third of their strength.

## Photographs

The film camera (docs/photo.md) knows the fair.

**The photo board** (`photo_board`, `LyudFairKit::PhotoBoard` in CityKitFair.cpp) stands on the sea side of the lane at a
62, i 9.6, between the poles at a 50 and 66 (across the lane a tree stands at a 58), its painted face to the lane like the
tents': a plywood cut-out 2.2 m wide with a wavy top, painted cell by cell in flat colours (2.5 cm cells, runs of a colour
merged into one quad: a strongman sailor in a striped vest flexing both arms and a mermaid with copper hair and a green
tail by the sea, the sun, a gull, a life ring, sand; no picture file and no words), two face holes 22 x 28 cm at 1.62 m
with a dark painted rim and their plywood edges, two posts and braces behind, one collision box.

- Residents: place `P-WFAIR-PHOTO` (kind `wfair_photo`): two `pose_spot`s 0.32 m behind the holes facing the lane and two
  `photo_spot`s 3.2 m before it facing the board; activity `wfair_pose` (13 and up, 3-6 min, while `wfair_open`, talk).
  `tools/peoplesim/run.sh wfair` counts it on Saturday (about 280 person-minutes; at least 60).
- The hero: E at the board (`wf_photo_board`, Saturday and Sunday 10-22, `"open": "photo_pose"`, `ULyudPhoto::PoseAtBoard`).
  Without a camera a toast says to bring one; a film in the pocket goes in by itself. The hero is put 0.44 m behind the
  hole on his side of the board's middle, facing the lane (his view looks out through the hole), "Smile!", and half a
  second later a passer-by takes a frame with his camera from 5.5 m before the board, a little toward his hole, the ring
  set for 5.5 m (his own setting is given back). The hero's head, hidden in first person, is shown for that capture only;
  the pawn is not hidden from it (`TakePicture(..., bWithHero)`). The frame carries `wfair_board`.
- Photographing residents: a resident doing `wfair_pose` behind the board, in the frame within 15 m, the lens before the
  painted face, adds `wfair_board` to the shot.

**Sights** (`ALyudFunfair::PhotoSights`, read only: nothing of the rides' logic changed): a frame within 120 m holds

| Tag | When | Where it is looked for |
|---|---|---|
| `wfair_lights` | the bulbs lit (the dusk fade past half) | each of the six warm lights before the tents and the cash booth |
| `wfair_chain` | the chain swing running at three quarters of its cruise or more | its crown |
| `wfair_boats` | a town boat past four fifths of that go's height, or the hero's own boat past 40 degrees | the boat under its pivot |
| `wfair_board` | a face in the photo board (above) | |

Each must be in the frame and in sight (`LookThrough`'s trace); its sharpness is the ring against its distance. A sharp
print (`SharpEnough`) sends the quest event `photo <tag>` (`TellPlaces`) and earns the stamp `photo_life/<tag>` (four new
pieces of the album's set «Город на плёнке»). The map place `wfair` «Ярмарочная аллея» (tools/ui_map.py: the lane's middle,
radius 75 m) names the prints taken on the lane and is a `place:` of them.

**The quest `wfair_photos` «Огни ярмарки»** (x_wfair.json): asked of the cashier at the cash window (topic
`wfair.cash.photos`): the owner wants pictures for next year's poster: the lights in the evening, the chain swing running,
the boats at the top. Stage `shots` (no_skip: `photo wfair_lights`, `wfair_chain`, `wfair_boats`), stage `show` (topic
`wfair.cash.photos.done` at the window): 40 roubles, two tickets and a film. The photo club's contest themes are code
(PhotoContestModel and the paper's TownPaperModel.h in step), so there is no contest theme of the fair.

Try it: teleport `wfair.photo` (12:00, before the board), the quest's stage jumps (`shots` at `wfair.evening`, 20:30, with a
camera and a film), `lyud.Photo.Develop` and P.

## The closing firework

On Sunday at 20:45, a quarter of an hour before the fair shuts, a small firework goes up over the sea for seven minutes.

- **When** (`StreetLifeModel.h`, condition `wfair_fireworks`, tested by `tools/streetsim`): Sunday 20:45-20:52, on a day
  the fair was open (`bFairDay`), when the morning's forecast for 20:45 and for 20:52 is fit for it (`FDayPlan::bFireworks`:
  under 0.1 mm/h, cloud under 0.8, wind under 9 m/s, `FireworksSky`) and the sky still is as it starts (no rain, cloud
  under 0.9, wind under 9 m/s: a shower or a squall mid-show ends it, the shells in the air burst and fade). Never on a
  holiday's day (`FNow::bFestival`, `ULyudFestivalSubsystem::IsFestivalToday`; the weekly market does not count): a
  festival's program has the sky then, and its own fireworks are on the pier. Only this bit gives way to a holiday; the
  fair itself stands and opens as on any weekend. `lyud.Street.Report` prints "Sunday's firework".
- **The show** is the festivals' own (`ALyudFireworks`, docs/festivals.md "Shows"), launched by the fair
  (`ALyudFunfair::SetFireworks` → `ULyudFestivalSubsystem::LaunchFireworks(watch, seconds)`): a barge 120 m out to sea
  from the kerb in front of the tea tent (funfair.json `fireworks.watch`, a 0 / i 4.6), for what is left of the seven
  minutes (four when forced at another hour), the last 45 s the finale, the boom late by the distance, a cheer at the
  end. No lights of its own beyond the show's three flash lights; nothing is allocated per frame.
- **The town** looks up: every shell sets the people's sky show (`SetSkyShow("fireworks")`), so out of doors heads go
  back (`look_sky`), the curious and the children point, photographers lift the camera (docs/town_manners.md "The
  sky's shows"), town talk gets `weather = fireworks` (the `sky_fireworks*` sets). The people on the lane are a gathering
  for it (`SetGathering("wfair_fireworks", "P-WFAIR", ..., Watch, the barge)`), so strollers stop and face the sea.
  `tools/mannersim/run.sh fair`: the people at the fair spend about 42% of the show looking up, pointing or
  photographing, against under 2% in the half hour before.
- **The organ** falls silent with the first shell (a 3 s fade) and stays silent until the fair shuts at 21:00.
- **Words**: bark sets `wf_fireworks` (anyone at the fair's places on Sunday while fireworks are up), `wf_fireworks_kid`,
  `wf_fireworks_crew` (the tents' and games' people), `wf_fireworks_organ` (the organ grinder) in `21_weekend_fair.txt`;
  the look-out (`wf_view`) has its own lines of it while the data's flag `wfair_fireworks` is set (the evening lines step
  aside: `"flag": "!wfair_fireworks"`), and they give the stamp too.
- **The stamp** `wfair/fireworks` (collection `wfair`, hint `city.coll.wfair.fireworks.hint`): 20 s on the lane during it
  (the frame's box a -72..72, i -3..36: from the kerb to the rides, arch to arch; funfair.json `fireworks.a`, `.i`).
  The diary writes `fair_fireworks` that evening (`tools/daylog/content.py`).
- **Try it**: developer mode's `wfair.fireworks` (forces the fair out, open, lit and the firework on; again: back to the
  date and the weather), teleport `wfair.fireworks` (the kerb, 20:44), or `lyud.Street.Force wfair_fireworks 1` with the
  fair out. `lyud.Funfair.Info` prints the firework's state, the show, the organ's silence and whether the hero is on the
  lane.

## The crew at work

The twelve work with the gestures the town already has (manners, `Private/People/BodyGestures.cpp`; no new clips or
props): weekend_fair.py writes their rows into `manners.json` just before the motor ship's block, and a row's `at` may
name one tent's place id as well as a place kind (`FManners::Fits`), so each tent's seller works in their own way.
Measured by `tools/mannersim/run.sh fair` (a Friday set-up and a Saturday morning): every one of them has the hands busy
for 41-85% of the time at work.

| Who | What they do |
|---|---|
| the set-up crew (Fri 17-20) | come with a bag of tools in hand (`carry_bag` on the way), sweep the spot with a broom (`mop` + broom, the bucket by them), bend to pick up pegs (`weed`), point, hands on the hips looking the work over, scratch the head, a stretch late on |
| apple, floss, tea | the hand held out over the pan, the drum, the samovar and turned slowly (`water` with nothing in it: an apple turned in the caramel, the floss wound on its stick, the tea poured), goods put down on the counter (`dominoes`), pointing them out |
| sweets, balloons | goods put down on the counter, pointing, waving people over; the balloon seller now and then points up (one got away) |
| cashier | tickets put down on the counter, the way to the rides pointed out, a look at the watch |
| cans, wheel, hoopla | wave people over, point at the game, a clap for a winner, hands on the hips |
| organ grinder | sways to his own tune most of the time, waves and points to the listeners |
| chain swing, boats | a look at the watch, hands behind the back, arms folded, a hand over the eyes at sunset; as a go starts with the keeper's bell the operator's hand goes up (`wave`), as it ends he points the next riders in (`point`): `ALyudFunfair::CueOperator` → `UPeopleLifeSubsystem::ReactManner`, once a go, only near |

Their words (`21_weekend_fair.txt`, text only): each stall, game, ride and the organ calls out its own (`at = P-WFAIR-*`),
the barkers and the organ grinder greet the player, and a customer has a short exchange with the seller, the cashier, the
barker or the organ grinder (`talk` with `doing2 = wfair_vend`). barksim's Wednesday leaves the `wf_*` sets out (the fair
is not there); on a Saturday all of them but Friday's `wf_set_up` find somebody.


## Sounds and voices

`tools/funfair_sounds.py` makes the organ's waltz (our own tune, a seamless 21 s loop), its evening tune
`wfair_organ_eve` (our own slow waltz, 32 bars in A minor turning to C major, soft stopped pipes with a tremulant and a
celesta, a seamless 63 s loop) and the keeper's bell; the files are the same bytes on every machine (seeded), the wavs are
imported on the Mac (`IMPORT_ONLY=funfair unreal/scripts/import_audio.py`; pools `wfair_organ`, `wfair_organ_eve`,
`wfair_bell` in `LyudSoundscape.cpp`). funfair.json's `music` names both loops (`loop`, `loop_eve`): the organ plays the
waltz while `wfair_open` lasts and the hero is within 110 m, and cross-fades (4 s) to the evening tune when `wfair_eve`
comes on and back if it goes off while open; while the evening's sound is not imported the waltz plays on.

The lane's life is procedural too (same script, numpy, seeded; peaks -4 to -8 dBFS; every loop built on a circle, so it
has no seam), pools in `LyudSoundscape.cpp` group Funfair:

| Pool | What | How it plays (`LyudFunfair.cpp`) |
|---|---|---|
| `wfair_crowd` (2 loops, 24 s and 27 s) | the murmur: two dozen voices near and far talking in turns (formant babble, no words), a laugh now and then, feet | funfair.json `emitters`: three points along the lane's middle, while `wfair_open` and the camera is within 130 m of the middle; gain 0.4 by day, swelling to 0.65 over 10 s once `wfair_eve` |
| `wfair_sizzle`, `wfair_floss` (4-5 s loops) | the caramel pan bubbling; the floss drum's whirr | emitters at the pan and the drum (`WATCH`), `close`: `AttachLoop(..., bClose)`, the room attenuation (gone at ~16 m) |
| `wfair_motor`, `wfair_chains` (4 s, 6 s loops) | the chain swing's drive under the crown; its chains jingling | on the crown while it turns within earshot; every 0.1 s (not every frame) the drive's pitch 0.55..1.05 and level 0.3..1 follow `R.V` / cruise, the chains' level its square; released (1.5 s) when it stands |
| `wfair_creak` (3 one-shots) | a boat's beam creaking | where a boat's swing turns back above 10 degrees (six times in ten), louder the higher it went |
| `wfair_rings`, `wfair_cans` (3 one-shots each) | a wooden ring on the bottles' necks; a rag ball and the cans clattering down | the acts' `sound` and their games' `hit` (`tools/city/content/x_wfair.json`), in place of the restaurant's clink |

Mac: `git lfs pull`, then `IMPORT_ONLY=funfair unreal/scripts/import_audio.py` (the loops come in looping by their
sidecars). Until then the new pools are empty and play nothing. `lyud.Funfair.Info` shows the lane's loops and each
ride's machine sound. Barks:
`tools/barks/lines/21_weekend_fair.txt` (sets `wf_*` by activity). The boards carry a year-round notice (`tools/paper/strings_src.py`, `lost/wfair`).

Tests:

| Command | What |
|---|---|
| `tools/funfairsim/run.sh` | all of the four below, then `weekend_fair.py --check` (a few seconds) |
| `tools/funfairsim/run.sh model` | the rides' model: cycles, rest, fly-out, the boats, the hero's pumping |
| `tools/funfairsim/run.sh clock` | `funfair.json`'s rides over whole cycles at the game's start, 8 days and 10 years on: no NaN, no jump across the cycle's wrap, every seat back on its spot at each stand |
| `tools/funfairsim/run.sh calendar` | `StreetLifeModel.h`'s conditions every 5 minutes of 2026-2028 (the New Year weekend too), a frost, a day of rain, a shower |
| `tools/funfairsim/run.sh data` | `check_fair_data.py`: the rides' places, things and cycles against the people's activities, the town's seats on the engine's rest pose of each seat (2 cm), the shops' goods, the collections, the quest, the crew's duties against the open hours |
| `tools/citysim/run.sh fair` | the city things: what the hero gets on a Saturday with and without the crew, on a Wednesday, without a ticket or money; candy apples; the collection's pieces; a line at every quarter hour of the week in every weather |
| `tools/peoplesim/run.sh wfair` | the real town through a Friday set-up, a Saturday and a Wednesday, the conditions by `StreetLifeModel.h`; every rider every second against the ride as the game turns it |
| `tools/peoplesim/run.sh wfair_edges` | a Sunday to its closing and after, a Saturday shower, a Monday |

The people's riders follow the game's rule for a go (`FWorld::CycleGoes`): a ride decides while it stands, so a go begun is
ridden to its end though the hour strikes, and a ride shut while it stands (a shower) stays at rest the next run: its riders
get off instead of sitting through a go that never comes.

Tests: `tools/funfairsim` (the rides' model; it also runs `python3 tools/town/wfair_check.py --check`: the fair's week (Friday's set-up, Saturday, Sunday, Monday) by StreetLifeModel.h's rules against the crew's duties, the things' hours and staff, the dated lines and the lights' stamp, the quest's stages and dev blocks, the collections, the goods and their icons, the words in three languages, the dev points on the paving before their things, and the paper's numbers), `tools/peoplesim/run.sh wfair` (the real town through a Friday set-up, a Saturday, a Saturday with a friend's orders: by the booth, at his side, seat 1 of each ride boarded only while it stands, beside him at the table; and a Wednesday; the photo board's posers too), `tools/mannersim/run.sh fair` (the crew's manners and the closing firework; also part of the full run), `tools/mannersim/run.sh friends` (the fair's invitations, counting and save), `tools/photosim/run.sh` (the fair's stamps), `tools/questsim/run.sh` (the photo quest), `tools/streetsim/run.sh` (the conditions, the firework's hours, weather and holidays).

## In the town

The fair lives outside the lane too, through the town's own systems (data, plus two small data hooks in plain-C++ models):

| Where | When | What |
|---|---|---|
| The paper, holidays page (`tools/paper/strings_src.py` WEEKLY, `town_paper.json` "weekly", `LyudPaper::FWeeklyEntry`) | Fri, Sat, Sun, Mon | Friday: it goes up tonight, open Sat/Sun from ten, the hoopla's barker, the evening waltz, tickets 4 ₽; Saturday: today till ten, lights at sunset; Sunday: the last day till nine; Monday: it has gone (swept, the weekend's tally). 3/3/2/3 wordings, the next each week |
| The paper's «Говорят в городе», letters' P.S., the staff's «Что говорят в городе?», greetings (`tools/rumours/rumours.py` kinds `ride`, `prize`) | the days after | a ride's first whole go (stamp `wfair_rides/*`: «катался на цепочной карусели») and a win at the hoopla or the cans (`wfair/rings`, `wfair/cans`); so Saturday's ride is in Sunday's paper and Sunday's in Monday's |
| Barks (`tools/barks/lines/21_weekend_fair.txt`, sets `wf_week_*`, `rumour_ride_*`, `rumour_prize_greet`) | Thu to Mon | residents on benches, by kiosks, at the market: it's coming (Thu, Fri; children on Friday), it's on (Sat, Sun away from the lane), the last evening (Sun 18-22), it's gone (Mon); two elders on a bench talk it over (Thu, Fri) |
| «Волна Людмиловска» (`tools/music/content.json` station `news_days`, `MusicModel.h` FDayNews) | Fri all bulletins, Sat 07:00/12:00 and 18:00, Sun 07:00/12:00 | the fair in the news: going up tonight; open till ten; the garlands and the evening waltz once it's dark; the last day |
| The diary's days (`tools/daylog/content.py` topics `fair`, `fair_chain`, `fair_boats`, `fair_carousel`, `fair_wheel`, `fair_prize`, `fair_lights`, `fair_fireworks`) | that evening | the first time at each tent, game or the organ (not the poster or the look-out), each ride's first go, a prize, the lights at sunset, the closing firework |

Pen-friend Tonya's letters ask about birds, places, fish and bird friends only (her topics are C++), so the fair reaches the
post through the P.S. of the townsfolk's replies and home letters. The boat's bell at 58 degrees fires no game event (only a
toast in `LyudFunfair.cpp`), so the town cannot talk of it yet.

Tests: `tools/papersim/run.sh` (the line on every Friday to Monday of 800 days, on the holidays page, never Tuesday to
Thursday, a new wording each week), `tools/musicsim/run.sh` (every news segment of 120 days laid out: 17 Fridays × 3,
Saturdays × 3, Sundays × 2, nothing else), `tools/barksim/run.sh` (the rumour kinds have greetings and details; the `wf_*`
sets are left out of its Wednesday's count, like the cruise's), `tools/daylog/run.sh` (where the fair's events land).

## Checking on the Mac

Nothing of the fair has been seen in Unreal yet. On the Mac, in this order (each import waits for a UE slot or runs
headless; close the editor on the project first):

1. Build the editor: `tools/wait_ubt_queue.sh` (LyudmilovskEditor Mac Development).
2. The bulbs' colours (UV2.y of `M_CityProp`, `FSkin::GlowTint`): `UnrealEditor-Cmd unreal/Lyudmilovsk/Lyudmilovsk.uproject
   -run=pythonscript -script=unreal/scripts/make_city_materials.py -unattended`.
3. The organ's two loops and the keeper's bell (`audio/sfx/funfair`): `IMPORT_ONLY=funfair UnrealEditor-Cmd
   unreal/Lyudmilovsk/Lyudmilovsk.uproject -run=pythonscript -script=unreal/scripts/import_audio.py -unattended -nosplash`
   (`S_wfair_organ_eve_01` is the one not yet imported).
4. The residents' candy apple: `Blender -b -P blender/humans/props.py -- --only candy_apple`, then
   `unreal/scripts/import_props.sh candy_apple`.
5. `unreal/scripts/build_scene01.sh` only if the Mac's Lvl_Scene01 is missing or older than its terrain and world map
   (the fair is not in the level: `ULyudFunfairSubsystem` spawns it at play from `Content/City/funfair.json`).

Then one command (builds nothing; about 10 minutes of game plus the waits for a slot and for the machine alone):

```sh
( nohup unreal/scripts/weekend_fair_verify.sh > unreal/Lyudmilovsk/Saved/Logs/wfair_verify.txt 2>&1 & )
```

It writes `Saved/WeekendFair/report.md` with the pictures as jpgs beside it (exit 1 if a check failed):

- a preflight of the imports above (what is missing or looks stale);
- one offscreen `-game` run (`weekend_fair_verify.py`, `WFV_PART=shots`, `tools/wait_ue_queue.sh`, no window, no mouse
  capture, no sound): `lyud.City.Weekday sat`, `lyud.Street.Force wfair_out/wfair_open/fair_rides 1`, the teleports
  `Dev.Tp wfair.*` and cameras placed from funfair.json; pictures `day_overview` (from the look-out), `day_lane`,
  `tents`, `tent_apples`, `cash`, `chain_running`, `chain_gate`, `boats`, `boats_lane`, `cans`, `luck`, `organ`,
  `hoopla`, `table`, then `wfair_eve 1` at the day's sunset: `evening_overview`, `evening_lane`, `evening_close`,
  `evening_chain`, at 21:30 `night_overview`, `night_lane`, `night_table`, a Wednesday `wed_overview`, `wed_lane`, and
  last the hero aboard (`Inventory.Give fair_ticket`, `lyud.Funfair.Ride P-WFAIR-CHAIN/chain_gate`): `chain_aboard`,
  `chain_aboard2`. A ride's angle is the calendar's, so each ride shot sets the clock a few seconds before a go and
  waits for it. Dumps: `lyud.Funfair.Info` before every picture, `lyud.Street.Report`, `lyud.City.Things`,
  `lyud.People.Report` (the fair's people kept). Checks: out and open by day, the evening on with the bulbs up, nothing
  on Wednesday, `hero ride` set aboard, every picture written;
- the log's ensures, errors and warnings that name Funfair, FairRides, wfair, FairGoods, FairToys or PeopleLife;
- a bench alone on the machine (`--exclusive`, `-ueexclusive`, `WFV_PART=bench`): the look-out at noon, Saturday with
  the fair open and the chain swing turning vs Wednesday, twice each in one process; `stat unit` and a `csvprofile` for
  30 s each (game, render, RHI and GPU ms from the CSV), frame times from the Slate tick, RSS and physical footprint;
  the difference is in the report.

`WFV_SHOTS=day_overview,chain_aboard` takes some pictures only; `WFV_SKIP_BENCH=1` / `WFV_SKIP_SHOTS=1` leave a part out.

## Open

- Residents waiting for a ride all stand on the gate's one spot, and step from the gate straight onto their seats.
- The crew's duty is kept only while `wfair_open` holds (`FWorld::DutyNow` skips a duty whose activity's condition is off):
  in a shower they leave the tents and come back after it (`peoplesim wfair_edges` prints it).
- A hero seated on a ride that is shut during its stand (a shower) sits until he presses Space (the fare comes back), with no
  word that the go is off.
- A game saved aboard before the go began loads with the hero ashore and the fare spent.
- The organ grinder's act plays no tune of its own (the loop is the music).
- Nobody of the town sits at the long table; the watch acts have no resident counterpart (their snack spots and queues are as before).

- The crew's duty runs by the clock, not by `wfair_open`: in a shower they stay at closed tents.
- The organ grinder's act plays no tune of its own (the loop is the music; the act's one-shot is `music_box`). He does not
  turn a crank: no gesture of the game does a crank's circle (the nearest, `water`, is a slow sweep), so he sways to the
  tune instead. A crank would be a new manner in `BodyGestures.cpp` with a hand anchor on the organ's handle.
- The tent sellers' "setting goods down" (`dominoes` standing) puts the hand down about a forearm under the chest, not
  onto the counter's top: `ANpcBody::HandsOnSurface` traces the top for a seated player only.
- Nobody of the town sits at the long table but a friend with the hero; the watch acts have no resident counterpart (their snack spots and queues are as before).
- With a friend (written in the cloud, not yet run in the engine): when he steps up to a gate while the ride turns, they
  wait at the gate and ride the next go; if he walks off without boarding they may ride one go alone. Boat 0 swings only
  while he pumps it, so a friend left in it sits still. A shower that shuts the fair at their hour calls the day off
  without a word. A load during the fair forgets it (the bond has counted it if they had met).
- The hoopla's barker stands at the booth's open front corner like the cans' (no animation of throwing rings for residents playing).
- Every tent's buyer carries a candy apple (the tents are one place kind, `wfair_stall`: the tea and the balloon tents' too);
  residents never carry a balloon, a pinwheel or a lantern (no free prop bit, and the props are one mesh each).
- The balloon on a hero-room shelf floats over it on its string; a balloon let go of does not fly away.
- The look-out's lights line (the stamp `wfair/lights`, the quest's last stage) goes by the clock, Saturday 17-22 and Sunday
  17-21: city things' lines cannot ask for `wfair_eve`, so in summer it says the garlands are lit before sunset, and on a day
  unfit for the fair (`bFairDay` false) while they are dark.
- A stamp stage does not look at the stamps already got (`ULyudQuests::BeginStage` counts `have` and `reach` only, and a stamp
  is announced once): whoever rode the chain swing or watched the lights before reading the poster waits at that stage for ever.
- The photo board: residents who pose stand behind it with their whole body (heads of the short miss the hole; children
  under 13 do not pose); nobody takes their picture with a camera prop. The hero stands 0.3 m behind the hole (his
  capsule against the board's collision): from 5.5 m the face shows through it, unchecked on the Mac. The first-person
  arms are whatever they were. No fair photographer on staff (the crew's duties are as they were).
- The closing firework keeps its 20:45 all the year: from May to July the sun is still up or just down then (a show in
  the dusk). Its hours could follow the sunset as `wfair_eve` does, within the fair's last hour.
- The organ falls silent rather than playing a last tune: there is no closing tune among the generated sounds yet
  (`tools/funfair_sounds.py` would make one; a pool `wfair_organ_last` would play once before the first shell).
- Nothing of the town's paper, radio or rumours knows of the firework yet; the hero's quest `wfair_weekend` does not ask
  for it.
- Not seen in the engine (written in the cloud on 2026-12-12).
