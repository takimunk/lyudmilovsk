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
| chain swing | 16 turns in 110 s, 70 s standing; chairs fly out by the real angle for the speed, the crown rises 1.5 m | a ticket; seat 0 |
| swing boats | 100 s, 50 s standing; the town's boats rock under an envelope | a ticket; boat 0 is his own pendulum: W/S pump it, the bell rings at 58 degrees |
| carousel (old fair) | 10 turns in 150 s, 90 s standing | 3 roubles at the gate |
| Ferris wheel (old fair) | one turn in 150 s, 90 s standing | 5 roubles; the gondola at the platform |

The hero boards with E at a gate while the ride stands (otherwise a toast says how long), sits until the go is over
(Space lets him off only while it stands; off before the start gives the fare back) and gets the stamp
`wfair_rides/<ride>` for a whole go. Collections `wfair` (the tents and games) and `wfair_rides`; quest `wfair_weekend`.

Engine: `ALyudFunfair` (the lane's actor: props as static instances, bulbs as instances in two materials that take turns,
moving parts out of Lumen and shadowless, a frame-rate tick only while a ride turns within 350 m or the hero is aboard),
`ULyudFunfairSubsystem` (spawns it in Lvl_Scene01, takes the acts with `"open": "ride"`), `ALyudFairRides` (the old rides on the
same clock), meshes `Private/City/CityKitFair.cpp`.

## Sounds and voices

`tools/funfair_sounds.py` makes the organ's waltz (our own tune, a seamless loop) and the keeper's bell; the wavs are made
and imported on the Mac (`IMPORT_ONLY=funfair unreal/scripts/import_audio.py`). Barks:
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

## Open

- Riders sit upright: a resident's body takes only the seat's yaw, not the chain's or the boat's tilt.
- Residents waiting for a ride all stand on the gate's one spot, and step from the gate straight onto their seats.
- The crew's duty is kept only while `wfair_open` holds (`FWorld::DutyNow` skips a duty whose activity's condition is off):
  in a shower they leave the tents and come back after it (`peoplesim wfair_edges` prints it).
- A hero seated on a ride that is shut during its stand (a shower) sits until he presses Space (the fare comes back), with no
  word that the go is off.
- A game saved aboard before the go began loads with the hero ashore and the fare spent.
- The organ grinder's act plays no tune of its own (the loop is the music).
