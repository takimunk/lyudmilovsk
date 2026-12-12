# The weekend fair on the promenade

A small travelling fair stands on the promenade's middle lane from Friday evening to Sunday night: five tents, a ticket
booth, a chain swing, swing boats, tin can alley, a wheel of luck, a barrel organ, and strings of coloured bulbs between
poles and two arches. Residents put it up, work in it and come to it; the hero buys, plays and rides. On weekdays there is
nothing there.

Everything is generated: `python3 tools/town/weekend_fair.py` (idempotent, `--check`; `tools/town/town_life.py` calls it
with the other add-ons) writes

| File | What |
|---|---|
| `Content/City/funfair.json` | the game's file: props, rides, garlands, lights, music |
| `Content/PeopleData/town_places.json` | 14 places `P-WFAIR*`, `P-RIDE-CAROUSEL`, `P-RIDE-WHEEL` |
| `Content/PeopleData/activities.json` | 14 rows `wfair_*`, `fair_ride_*` |
| `Content/PeopleData/townsfolk.json` | 11 residents get a weekend job at the fair (duties Fri 17-20, Sat, Sun) |
| `Content/City/extra_places.json` | the plots of the city things (tents, gates, the poster, the look-out) |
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
| `wfair_eve` | open and later than 45 minutes before sunset: the bulbs glow, warm lights under the strings |
| `fair_rides` | the old fair's carousel and wheel (their own hours; residents ride by the same condition) |

Try it: `lyud.City.Weekday sat`, or `lyud.Street.Force wfair_out 1` + `wfair_open 1` (+ `wfair_eve 1`), or developer
mode's actions `wfair.open`, `wfair.evening`, `wfair.ticket` and the teleports of group `wfair`.
`lyud.Funfair.Info` prints the state; `lyud.Funfair.Ride P-WFAIR-CHAIN/chain_gate` asks for a go; `lyud.Funfair 0`
before the level opens leaves the fair out.

## The lane

Frame: `K0 = (170.46, 1217.9)`, a metres north along the kerb, i metres inland. Tents at i 9.6 facing inland (a -40 toffee
apples, -20 candy floss, 0 tea and bagels, 20 sweets, 40 balloons and toys); across the lane the cash booth with the poster,
tin can alley, the organ, the wheel of luck; behind them the chain swing and the boats. Poles every 20 m on both sides carry
27 strings (about 780 bulbs).

Each tent has a seller (a resident with a weekend job), a counter with a queue of three (docs/counters.md) and a shop.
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
`wfair_rides/<ride>` for a whole go. Collections `wfair` (the tents and games) and `wfair_rides`; quest `wfair_weekend`.

Engine: `ALyudFunfair` (the lane's actor: props as static instances, bulbs as instances in two materials that take turns,
moving parts out of Lumen and shadowless, a frame-rate tick only while a ride turns within 350 m or the hero is aboard),
`ULyudFunfairSubsystem` (spawns it in Lvl_Scene01, takes the acts with `"open": "ride"`), `ALyudFairRides` (the old rides on the
same clock), meshes `Private/City/CityKitFair.cpp`.

## Sounds and voices

`tools/funfair_sounds.py` makes the organ's waltz (our own tune, a seamless loop) and the keeper's bell; the wavs are made
and imported on the Mac (`IMPORT_ONLY=funfair unreal/scripts/import_audio.py`). Barks:
`tools/barks/lines/21_weekend_fair.txt` (sets `wf_*` by activity). The boards carry a year-round notice (`tools/paper/strings_src.py`, `lost/wfair`).

Tests: `tools/funfairsim` (the rides' model), `tools/peoplesim/run.sh wfair` (the real town through a Friday set-up, a Saturday and a Wednesday).

## Open

- Residents waiting for a ride all stand on the gate's one spot, and step from the gate straight onto their seats.
- The crew's duty runs by the clock, not by `wfair_open`: in a shower they stay at closed tents.
- The organ grinder's act plays no tune of its own (the loop is the music).
