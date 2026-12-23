# First hours, part D: the cable car, the bicycle, a library book, the club hall's first things (2026-12-23)

Branch `interact-1222-r11d` from `interact-1222-r10` (PR #286). Round 11 of docs/audits (BRIEF "Round 10" / "Round 11"):
go deep on the interactions a player meets in the first hours, frame by frame, and bring the weakest beats up to the best
scenes. Not redone: doors, seats (`LyudBenchSit`, `HeroSeat`, the shared `SitOn`), meals, the pocket drink, vending,
counters, the ticket box and conductor, the bird feeder (`first_hours_a/b_1222.md`). No engine was used: every beat below
is read from the code, and the timing ones are checked offline in `tools/firsthourssim` (the models are the game's own
header, `Private/RideFeelModel.h`).

## The audit table

Meets: a guess for a usual first hours. Fails: the bar points (BRIEF "The bar") at the start of this round, with the place
on `interact-1222-r10`. Rank: most met and weakest first.

| Rank | Interactive | Meets | Fails at the start (file:line on r10) | Status |
|---|---|---|---|---|
| 1 | Cable car: cabin door, by hand and by itself | every ride, 2-4 times | 4: the door's sound was tied to the sim's events: the departure's played when the doors had **already shut** (`Transport/LyudTransport.cpp:1457`, `Depart` is emitted once `Door <= 0`), and a door opened or shut by hand (E, `:1840`), or opened again for a body in the doorway, was silent; 2: no hand at the door | fixed: heard as the leaf sets off, whoever moves it; the hand to the leaf |
| 2 | Book reader: opening and shutting | every reading session | 3/5: the page "fade" set the widget's render opacity, which never reached the page: `SLyudBookReader::OnPaint` draws every box and text with its own colours (`Books/SLyudBook.cpp:368` vs `:553-621`). The page came up whole in one frame over a book still in the lap, and went in one frame on Esc/Tab/dusk while the book was still up (`Books/LyudBooks.cpp:705`) | fixed: in with the book's rise (0.3 s), out (0.18 s) before the book is half way down |
| 3 | Cable car: the call panel and the pick on the map | every trip from a station | 2/4: E opened the map with no hand and no sound (`Transport/LyudTransport.cpp:1857`); a pick on the map was silent (`SLyudTransitWidgets.cpp:676`) | fixed: finger on the call strip with a click; the panel's ding for a taken call (aboard: a click) |
| 4 | Bike: letting go of a led bike (R) | several times an hour | 3/2: it dropped onto its stand in one frame (lean -3° to the parked roll, the stand down), the hands snapping off the bars (`Bikes/HeroBike.cpp:252`, `Release` -> `ALyudBike::Park`) | fixed: set down over 0.45 s: stand (clack), lean, hands |
| 5 | Bike: getting on from his feet (E) | several times an hour | 2/3: the hands were on the grips from the first frame (`Weight = 1` at `Mount`, `HeroBike.cpp:187`; `RiderPose` hands weight 1, `LyudBike.cpp:530`) | fixed: they reach the bars over 0.27 s and close as they get there; off in the last moments of getting off |
| 6 | Club booth (the owner's window, T): the game's first shop | first minutes, then now and then | 4/5/2: a purchase made no sound and nothing passed between them; the goods were in the pocket when the screen shut (`BoothOwner.cpp:286`); T during a talk with him opened the shop over the talk's panel | fixed: coins on the ledge per sale, the hand takes the goods off the ledge as the screen shuts; T waits for the talk |
| 7 | Library desk: taking and giving back a book | a few times a week | 4: silent (`Books/SLyudBook.cpp:905`, `:925`) | fixed: the stamp (a wooden knock), then the book into his hands / onto the desk |
| 8 | Bike: the steering after getting on from leading it | often | 3: the ride's `Steer` started from whatever was left in it (Lead never wrote it) | fixed: straight |
| 9 | Cable car: arrival | every ride | passes: chime, "arrive" voice and toast, the hum runs down over 1.5 s, doors (now heard as they move) | nothing more |
| 10 | Cable car: boarding, "where to" inside, seated reading (R) | every ride | passes (PromptAllows, the rider, the welcome toast); the seat itself is the shared `SitOn` (not ours, r10 glided it) | nothing |
| 11 | Club: talking to the owner (the first E) | first minute | passes: the view turns to his face over 0.3-0.6 s (`ANpcTalkDirector::StartTurn`), lines voiced | nothing |
| 12 | Club: getting up from the computer | first minute | the seat's cutscene (`HeroSeat`, not ours) | not touched |
| - | Bike bell | - | there is **no bell**: no key, no code, and the only pool `bicycle_bell` is an alias of an elevator's ding (`sound_alias.json`) | not invented (a new key, a new activity and no real take: see "Left") |
| - | Cabin handrail | - | the cabin kit has no handrail (`Content/Transport/kit.json` cabin: benches, walls, the hanger outside) | nothing to hold |

## Beat by beat, before and after

### 1. The cable car: a ride from the club's upper station

| t | Before | After |
|---|---|---|
| walks up to the panel | `[E] Call a cabin` | same |
| E | the map is up the same frame; the hand stays at his side; silence | the right hand goes to the panel's call strip (16 cm out, 78 cm up on its face) for 0.4 s with a click (`sail_block_click`), as the map fades up over it; out of reach (the line shows from 2.2 m), the click alone |
| picks a station | the footer says "called", silence | the panel answers with a soft ding (`lift_ding`, 0.35); a trip changed from inside the cabin: a click |
| the cabin comes in | chime, the door's hiss (on the `Arrive` event, which is also when the leaf starts: right) | chime; the hiss as the leaf sets off (the same moment) |
| he walks in | welcome toast | same |
| E at the door to shut it | the door shuts in silence; the hand stays down | the hand goes to the leaf's edge by the jamb (its middle when shut and opened by hand), and the hiss-and-thump plays as the leaf sets off (1.6 s door, 1.9 s take: the thump lands as it shuts) |
| the dwell ends, the doors shut | silent while the doors moved; the sound came ~1.6 s later, at `Depart`, when they were **shut** | heard as they set off |
| a body in the doorway | the door reopened in silence | heard reopening |
| arrival | chime, voice, toast; door sound at `Arrive` | the same, the door heard as it moves |

What stays changed: the trip in the sim (as before). Cost: one float and one byte per cabin, compared once a frame inside
the loop that already drives the cabins; a sound only within 60 m.

### 2. The bicycle

Getting on from his feet (E), 1.7 s:

| t (s) | Before | After |
|---|---|---|
| 0.00 | the body is beside the bike in the mount pose with both hands **on the grips at once** | the body is beside the bike, the hands still where the walk had them |
| 0.03-0.27 | - | the hands go out to the bars (0.04, 0.31, 0.67, 0.95), the fingers close only once there (grip 0 until 0.6 of the way) |
| 0.5 | leans, the right leg swings up behind | same, with the hands on the bars |
| ~1.4 | the stand kicks up (its clack) | same |
| 1.7 | riding; the steer is whatever was left (from a led bike: anything) | riding; the steer starts straight |

From leading it (R, then E) the hands are on the bars already: unchanged. Getting off: the stand comes down early with the
hands on, they open and come away in the last 0.2 s as he stands (they snapped to his sides at the end).

Letting go of a led bike (R), before: in one frame the bike went from -3° to the parked roll and its stand came down; the
clack, and the arms back at his sides. After (0.45 s, `RideFeelModel.h`):

| t (s) | stand | lean | hands | heard |
|---|---|---|---|---|
| 0.05 | 0.11 | 0.00 | 1.00 | |
| 0.15 | 0.66 | 0.01 | 1.00 | the stand's clack |
| 0.25 | 1.00 | 0.30 | 0.86 | |
| 0.30 | 1.00 | 0.54 | 0.53 | |
| 0.40 | 1.00 | 0.93 | 0.00 | |
| 0.45 | 1.00 | 1.00 | 0.00 | `Park` (no jump: the same lean, stand and bars) |

The bars fall to the stand's side with the lean (they jumped to -12° at `Park`). While it is set down the bike's line is
gone and E/R do nothing (half a second). Sitting down (`SitOn`) and swimming still let go at once (`LetGo(true)`).

### 3. A library book

| t | Before | After |
|---|---|---|
| at the desk, "take" | silent | the stamp (`sail_rudder_knock`, the town's `stamp_thump` stand-in), then the book into his hands (`diary_take`) 0.35 s later; giving it back: the stamp, then `diary_close` |
| R / E to read (seat, cabin, room) | `diary_open`; the whole page on the first frame; the book rising from the lap under it | `diary_open`; the page eases up with the book (page / book: 0.13/0.2, 0.58/0.5, 0.97/0.8, 1/1 at 0.33 s) |
| D / click | the leaf's sheet and the page sound | same |
| Esc / Tab / the dusk / the diary | `diary_close`; the page gone in one frame while the book was still up | `diary_close`; the page fades out in 0.18 s while the book goes down (gone with the book still 0.48 up); the page takes no clicks then, the keys and look are back at once |

### 4. The club hall: the first things

The game wakes him at the club computer (`ULyudTopiMind::Wake`, the `awakening` quest: leave the computer, talk to the
owner, out the club door, the cable car's upper station). The first E is the talk with the owner at his window (the view
already turns to his face); the first trade is the booth's T.

| t | Before | After |
|---|---|---|
| T at the window | the shop screen | same (not while a talk with him is going on: it waits for the talk) |
| buys bird feed | the status line; silence | coins counted onto the ledge (`rest_coins`, at the ledge) |
| Esc / closes | the screen goes; the goods are just in the pocket | the right hand reaches the ledge (48 cm ahead toward him, 102 cm up) for 0.55 s and `diary_take` as the fingers get there; nothing bought: nothing |

## The unexpected player

| Interactive × disruption | Result |
|---|---|
| Bike set-down × E or R twice fast | ok: the second press does nothing until it is down (the line is gone for 0.45 s) |
| Bike set-down × walks off at once | ok-ish: the bike stays, the hands fade over the second half (an arm may stretch for up to 0.2 s: see Doubts) |
| Bike set-down × sits on a bench / steps into deep water | ok: let go at once (`LetGo(true)`, the seated check releases) |
| Bike set-down × teleport, wake-up, dev | ok: `DropNow` releases (resets `ParkT`) |
| Bike set-down × save mid-way | ok: the bike has a holder, so it is saved where it is with `ParkedLean 0` and loads on its stand |
| Bike set-down × Tab/J/M/Esc | ok: the set-down runs on in `HeroTick`; no line over the screen |
| Bike getting on × Esc/Tab | unchanged (no input taken during the mount) |
| Cabin door × E twice | ok: the second E (after the 0.3 s cooldown) turns the leaf back, heard once more (it really reverses) |
| Cabin door × a hold in the hand (food, rod) | ok: `TouchToward` refuses, the door works, no hand |
| Cabin door × load | ok: a load starts with "not seen" (no sound); a jump of half the door or more is not a movement (offline check) |
| Call panel × on the bike / leading it | ok: unchanged guards (no panel line from the saddle; the bike's line holds the slot while led) |
| Call panel × Esc/Tab/M/E on the map | ok: closes as before; the touch is 0.4 s and ends by itself |
| Call pick × the map opened from the club board | ok: `From < 0`, nothing can be picked (as before), no ding |
| Book × Esc in the first 0.3 s | ok: it fades out from where it got to |
| Book × opened again during the fade-out | ok: the leaving page is taken off at once (`Show` -> `DropLeaving`) |
| Book × the diary (Tab) over it, the dusk, rain | ok: `Close` fades it; the diary's own book takes the hand |
| Book × save/load | ok: `Deinitialize` drops the leaving page |
| Book × the pause menu during the fade | ok: the page's own Slate tick fades it to nothing; it is taken off when the game ticks again |
| Desk × take and return fast | ok: the second stamp restarts the follow-up sound (one "into the hands" or "on the desk", the last) |
| Booth × walks out of reach before closing | ok: no hand (`TouchToward` refuses), in the pocket |
| Booth × the owner leaves (his hour) with the screen up | ok: reset in `SetAway`, no reach on the next visit |
| Booth × T during a talk | fixed: waits for the talk |
| Booth × other shops' sales | ok: counted only while his screen is the one open |
| Gamepad | unchanged: these keys had no gamepad twins before (E/R/T are keyboard here); nothing new was keyed |

## Checks

All run in this checkout after the changes:

- `bash tools/firsthourssim/run.sh`: 265 checks, 0 failed (new: the set-down's order and its end matching `Park`, the hands
  before the lean on getting on, the door's sound per movement and none for a jump, the page with the book). It found a
  bug in the first door code: the first look took "not seen yet" for opening, so a cabin's first real opening was silent.
  `run.sh trace` prints the tables above.
- `bash tools/transportsim/run.sh test`: all ok. `bash tools/booksim/run.sh`: 68, 0 failed; `run.sh reading`: 77, 0 failed.
- `python3 tools/check_unity_names.py`: 0 duplicated, 1 shadowed (the same as on r10: `LeafX`, Railway vs ForestFloor).
- `python3 tools/city/silent_sounds_audit.py --strict`: exit 0. Every pool used is imported: `cabin_door`, `sail_block_click`,
  `lift_ding`, `sail_rudder_knock`, `diary_take`, `diary_close`, `rest_coins`.
- `python3 tools/check_localization.py`: 31966 keys, the same 11 problems as r10 (icon pictures not in this checkout);
  `python3 tools/check_data.py`: the same 1 problem. No new words were added.

Cost: nothing new ticks. The door check is a compare per cabin in the loop that already drives them; the bike's set-down
runs in `HeroTick` (already running while a bike is held); the page's alpha only while it fades (a paint invalidation a
frame for 0.3 s / 0.18 s); the booth's checks are in its existing tick; one `TActorIterator` over the single talk director,
only on the frame T is pressed. No allocation per frame, no `MarkRenderStateDirty`.

## Left, and doubts

- **No bike bell.** Adding one is a new key and a new activity, and the only sound is an elevator's ding standing in. With
  a real bell take imported (`audio/sounds.json` already describes `bicycle_bell`), a thumb flick on the left bar (the
  bike's hand pose, `FBikeRiderPose::FHand::Close`) and a key would be a small next step.
- **No handrail in the cabin** (the kit has none). A standing rider's hand could rest on the window ledge while the cabin
  moves; that needs the ledge's place from the kit.
- **The booth's ledge** is placed from the hero (48 cm ahead toward the owner, 102 cm up), not from the booth's geometry,
  which this branch does not know. If it reaches through the glass or short of the counter, move `LedgeAt`.
- **The cabin door's hand**: the leaf's edge is taken as half the opening on from the leaf's own offset (plug door, kit
  `slide -1.14`, `clear_w 1.1`); the old box cabin gets the door's middle.
- **The call strip** is the station panel's amber strip (`LyudStationBuild.cpp:995`); the vestibules' panels come from
  `vestibules.json` and may stand differently.
- **Walking off during the set-down** stretches the arm toward the bars for up to ~0.2 s before the hands are off.
- **Render opacity**: if UE does push a widget's render opacity into hand-made draw elements after all, the reader's own
  render opacity is no longer set, so nothing is faded twice.
- Seats in the cabin are the shared seat code's (r10's glide); the club computer's stand-up is the seat's cutscene.

## Must be seen in the engine

| # | Where | Do | Must happen |
|---|---|---|---|
| 1 | any cable-car station, a cabin standing with its doors open | stand by the door, E; E again | the right hand goes to the leaf's edge by the jamb and the hiss-thump plays as it starts to shut; E: it opens again with the sound and the hand to the leaf's middle. Wait for the dwell to end: the sound as the doors **start** to shut, not after |
| 2 | a station's call panel | E, pick a station on the map | a finger on the amber strip under the panel's screen with a click as the map comes up; on the pick a soft ding from the panel. If the finger is off the strip, fix the `FVector(16, 0, 78)` in `UpdatePlayer` |
| 3 | `Bike.Goto club`, walk to a bike | E | the hands go out to the bars in the first quarter second and close on them; no hands on the grips at the first frame |
| 4 | the same, leading it (R) | R | the stand comes down with its clack, the bike leans over onto it, the bars fall to the stand's side, then the hands come off: half a second, no jump at the end |
| 5 | the same, riding, E to get off | - | the hands come off the bars as he stands, not before; after leading it and getting on, the bars are straight |
| 6 | `lyud.Books read` (a book on loan) on a bench | open, then Esc | the page comes up with the book (no whole page on the first frame), and on Esc fades out while the book goes down; no click lands on the town through the fading page |
| 7 | the library desk (`dev` action `books.desk`) | take a book, give one back | a stamp knock, then the book's sound a third of a second later |
| 8 | the club, the owner at his window | T, buy feed, Esc | coins on the ledge at each sale; after Esc the hand reaches the ledge and takes it (with a small sound). Check the ledge's height against the window |
| 9 | the club, talking to the owner | press T during the talk | nothing; T after the talk opens the shop |
| 10 | a cabin seen from the platform for a few minutes | - | the door heard once as it opens and once as it shuts per stop, never doubled, never at a still door |
