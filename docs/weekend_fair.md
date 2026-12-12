# The weekend fair on the promenade

A small travelling fair stands on the promenade's middle lane from Friday evening to Sunday night: five tents, a ticket
booth, a chain swing, swing boats, tin can alley, a wheel of luck, a hoopla, a barrel organ, a long table by the tea tent,
and strings of coloured bulbs between poles and two arches. Residents put it up, work in it and come to it; the hero buys, plays and rides. On weekdays there is
nothing there.

Everything is generated: `python3 tools/town/weekend_fair.py` (idempotent, `--check`; `tools/town/town_life.py` calls it
with the other add-ons) writes

| File | What |
|---|---|
| `Content/City/funfair.json` | the game's file: props, rides, garlands, lights, music |
| `Content/PeopleData/town_places.json` | 15 places `P-WFAIR*`, `P-RIDE-CAROUSEL`, `P-RIDE-WHEEL` |
| `Content/PeopleData/activities.json` | 14 rows `wfair_*`, `fair_ride_*` |
| `Content/PeopleData/townsfolk.json` | 12 residents get a weekend job at the fair (duties Fri 17-20, Sat, Sun) |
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
| `fair_rides` | the old fair's carousel and wheel (their own hours; residents ride by the same condition) |

Try it: `lyud.City.Weekday sat`, or `lyud.Street.Force wfair_out 1` + `wfair_open 1` (+ `wfair_eve 1`), or developer
mode's actions `wfair.open`, `wfair.evening`, `wfair.ticket` and the teleports of group `wfair`.
`lyud.Funfair.Info` prints the state; `lyud.Funfair.Ride P-WFAIR-CHAIN/chain_gate` asks for a go; `lyud.Funfair 0`
before the level opens leaves the fair out.

## The lane

Frame: `K0 = (170.46, 1217.9)`, a metres north along the kerb, i metres inland. Tents at i 9.6 facing inland (a -40 toffee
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
| `P-WFAIR-LUCK/luck_wheel` | `wf_luck` | 2 ₽, aim: one spin, two sweets, 3 a day |
| `P-WFAIR-RINGS/rings_counter` | `wf_rings` | 3 ₽, aim: 5 rings, 6 points (faster, narrower than the cans), a pinwheel, 3 a day; its own barker |
| `P-WFAIR-TABLE/table_town`, `table_sea` | `wf_table` | sit 10 min at the long table (eat what you bought from the pocket); lines by day, evening, Sunday's last evening, wet benches. Residents do not use it |
| `P-WFAIR-ORGAN/organ_box` | `wf_organ` | 1 ₽ in the hat, 4 min |
| `P-WFAIR-LOOK/wfair_view` | `wf_view` | the lights from the kerb (any hour) |
The goods are items with icons: `candy_apple`, `candy_apple_nut`, `lollipop_rooster`, `sugar_nuts`, `fair_pryanik`,
`balloon`, `toy_pinwheel`, `paper_lantern`, `fair_ticket` (icon sheet `design/icons_wfair/sheet_1.json`, cut on the Mac
by `tools/icons_from_sheets.py`).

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
`wfair_rides/<ride>` for a whole go. Collections `wfair` (the tents, the games, the caramel and the floss watched, the lights: 12 pieces) and `wfair_rides`; quest `wfair_weekend`.

Engine: `ALyudFunfair` (the lane's actor: props as static instances, bulbs as instances in two materials, moving parts out
of Lumen and shadowless, a frame-rate tick only while a ride turns within 350 m or the hero is aboard),
`ULyudFunfairSubsystem` (spawns it in Lvl_Scene01, takes the acts with `"open": "ride"`), `ALyudFairRides` (the old rides on the
same clock), meshes `Private/City/CityKitFair.cpp`.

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

## Sounds and voices

`tools/funfair_sounds.py` makes the organ's waltz (our own tune, a seamless 21 s loop), its evening tune
`wfair_organ_eve` (our own slow waltz, 32 bars in A minor turning to C major, soft stopped pipes with a tremulant and a
celesta, a seamless 63 s loop) and the keeper's bell; the files are the same bytes on every machine (seeded), the wavs are
imported on the Mac (`IMPORT_ONLY=funfair unreal/scripts/import_audio.py`; pools `wfair_organ`, `wfair_organ_eve`,
`wfair_bell` in `LyudSoundscape.cpp`). funfair.json's `music` names both loops (`loop`, `loop_eve`): the organ plays the
waltz while `wfair_open` lasts and the hero is within 110 m, and cross-fades (4 s) to the evening tune when `wfair_eve`
comes on and back if it goes off while open; while the evening's sound is not imported the waltz plays on. Barks:
`tools/barks/lines/21_weekend_fair.txt` (sets `wf_*` by activity). The boards carry a year-round notice (`tools/paper/strings_src.py`, `lost/wfair`).

Tests: `tools/funfairsim` (the rides' model), `tools/peoplesim/run.sh wfair` (the real town through a Friday set-up, a Saturday and a Wednesday).

## In the town

The fair lives outside the lane too, through the town's own systems (data, plus two small data hooks in plain-C++ models):

| Where | When | What |
|---|---|---|
| The paper, holidays page (`tools/paper/strings_src.py` WEEKLY, `town_paper.json` "weekly", `LyudPaper::FWeeklyEntry`) | Fri, Sat, Sun, Mon | Friday: it goes up tonight, open Sat/Sun from ten, the hoopla's barker, the evening waltz, tickets 4 ₽; Saturday: today till ten, lights at sunset; Sunday: the last day till nine; Monday: it has gone (swept, the weekend's tally). 3/3/2/3 wordings, the next each week |
| The paper's «Говорят в городе», letters' P.S., the staff's «Что говорят в городе?», greetings (`tools/rumours/rumours.py` kinds `ride`, `prize`) | the days after | a ride's first whole go (stamp `wfair_rides/*`: «катался на цепочной карусели») and a win at the hoopla or the cans (`wfair/rings`, `wfair/cans`); so Saturday's ride is in Sunday's paper and Sunday's in Monday's |
| Barks (`tools/barks/lines/21_weekend_fair.txt`, sets `wf_week_*`, `rumour_ride_*`, `rumour_prize_greet`) | Thu to Mon | residents on benches, by kiosks, at the market: it's coming (Thu, Fri; children on Friday), it's on (Sat, Sun away from the lane), the last evening (Sun 18-22), it's gone (Mon); two elders on a bench talk it over (Thu, Fri) |
| «Волна Людмиловска» (`tools/music/content.json` station `news_days`, `MusicModel.h` FDayNews) | Fri all bulletins, Sat 07:00/12:00 and 18:00, Sun 07:00/12:00 | the fair in the news: going up tonight; open till ten; the garlands and the evening waltz once it's dark; the last day |
| The diary's days (`tools/daylog/content.py` topics `fair`, `fair_chain`, `fair_boats`, `fair_carousel`, `fair_wheel`, `fair_prize`, `fair_lights`) | that evening | the first time at each tent, game or the organ (not the poster or the look-out), each ride's first go, a prize, the lights at sunset |

Pen-friend Tonya's letters ask about birds, places, fish and bird friends only (her topics are C++), so the fair reaches the
post through the P.S. of the townsfolk's replies and home letters. The boat's bell at 58 degrees fires no game event (only a
toast in `LyudFunfair.cpp`), so the town cannot talk of it yet.

Tests: `tools/papersim/run.sh` (the line on every Friday to Monday of 800 days, on the holidays page, never Tuesday to
Thursday, a new wording each week), `tools/musicsim/run.sh` (every news segment of 120 days laid out: 17 Fridays × 3,
Saturdays × 3, Sundays × 2, nothing else), `tools/barksim/run.sh` (the rumour kinds have greetings and details; the `wf_*`
sets are left out of its Wednesday's count, like the cruise's), `tools/daylog/run.sh` (where the fair's events land).

## Open

- Residents waiting for a ride all stand on the gate's one spot, and step from the gate straight onto their seats.
- The crew's duty runs by the clock, not by `wfair_open`: in a shower they stay at closed tents.
- The organ grinder's act plays no tune of its own (the loop is the music).
- Nobody of the town sits at the long table; the watch acts have no resident counterpart (their snack spots and queues are as before).
- The hoopla's barker stands at the booth's open front corner like the cans' (no animation of throwing rings for residents playing).
