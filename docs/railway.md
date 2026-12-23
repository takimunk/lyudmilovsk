# The sea railway

A single track comes out of a tunnel in the sea cliff just south of the club, crosses the beach path at a level
crossing, stops at the beach halt on piles at the water's edge and runs straight out to sea along a low bank, its rails
a hand's breadth under the water at high tide (as in *Spirited Away*), to a small island 2.3 km off (the island halt),
and on, past the island, to the horizon, where the train fades into the haze; then it comes back. One old two-car train
of a Showa-era Japanese local line runs it, every hour, day and night. The setting sun stands over the line's far end.

## Files

| What | Where |
|---|---|
| The line, authored | `unreal/Lyudmilovsk/Content/Railway/railway.json` |
| Resolved against the ground (per checkout, not committed) | `python3 tools/railway.py` → `Content/Railway/railway_built.json` (`--plot` profile, `--check`) |
| Timetable and motion, plain C++ | `Source/Lyudmilovsk/Private/Railway/RailRun.h/.cpp`; outside the engine `tools/railsim/run.sh test|table` |
| Game: subsystem, track, train, crossing, wake | `Public/Railway/LyudRailway.h`, `LyudRailTrack.h`, `LyudTrain.h`, `LyudLevelCrossing.h`, `LyudTrainWake.h` |
| The kit (train, crossing, shelter, nameboard, mast, sleeper, island) | `blender/railway/rail_kit.py` → `design/railway/game/rail_kit.glb` + `Content/Railway/kit.json` (seats, doors, lamps) |
| Sounds (synthesized, no service) | `tools/railsim/rail_sounds.py` → `audio/sfx/railway/*.wav` |
| Import | `unreal/scripts/import_railway.sh` (kit → `/Game/Railway/Meshes/rail_kit`, sounds → `/Game/Audio/Railway`) |
| Offscreen check | `unreal/scripts/test_railway.sh` (`RAILTEST_ONLY=day,night,far`, or `riders`: residents ride back from the island; `trees`: the island's plants up close; `sunset`: the train leaves the island into the low sun, past a still camera on the water, then a longer lens follows it into the haze; `tools/frames_to_mp4.py` joins the frames) → `Saved/RailwayTest/*.png` |

## The line

Map metres (`tools/world_map.py`'s frame: X west to the sea, Y north). The line runs along +X at Y = -60; *s* is the
distance along it from the tunnel's dark end (map x -160).

| Place | s | map x | Rail head |
|---|---|---|---|
| The tunnel's dark end (the train waits here, unseen) | 0 | -160 | -41.35 |
| The mouth: a concrete headwall in the cliff's foot, a hood over the bore | 283 | 123 | -41.35 |
| The level crossing (the beach path) | 289.5 | 129.5 | ~1 m over the sand |
| The beach halt: a timber deck on piles, a ramp down to the path by the crossing | 342 | 182 | sea + 0.47 |
| The bank goes under the water (2 % down from the mouth) | ~370 | 210 | sea - 0.3 (high tide) |
| The island halt (the island levelled along the track) | 2564 | 2404 | sea + 1.0 |
| The train is gone into the haze | 18660 | 18500 | sea - 0.3 |
| The line's end (the train lies over, then comes back) | 20160 | 20000 | |

The rail head stands 0.3 m under the sea level of the map (`SEA_Z`, which is high water: the tide thread's tide only
lowers the water), so at high tide the rails are just under the surface and at low tide the bank stands dry. Everything
that reads the water reads `ALyudSea` at run time (SampleSurface), never a fixed height.

The bank: ballast crest 5.2 m wide, armour stones at 1:1.5 down to the bed (or the beach); masts every 45 m on the north
side with the contact wire 5.3 m over the rails and its messenger sagging between them; sleepers to a little past the
island. The bank's chunks near the coast and the island carry the component tag `LyudSeaBed`, which `ALyudSea`'s depth
map counts as the bed, so the waves shrink and break over the bank and round the island. One can walk along the crest.

The tunnel's mouth needs a hole in the landscape under its hood: `tools/terrain.py`'s `railway_holes()` reads
`railway_built.json`'s `terrain_holes` (`build_scene01.sh` runs `tools/railway.py` before the terrain).

## The timetable

`RailRun` simulates one way at a time (accelerate 0.45 m/s², brake 0.6, 16 m/s on the bank, 7 by the tunnel, the
crossing and the beach, 9 on the island; 45 s at each halt, the doors open 2.5 s after it stops and shut 6 s before it
leaves) and plays the period on the game calendar (`ULyudRailwaySubsystem::NowSeconds`: seconds since 1 January 2026
on the calendar, plus a test offset). A run: out of the tunnel at minute 0, beach halt, island halt (~4 min later),
gone into the haze at ~24 min, back at the island at ~48 min, the beach, into the tunnel. A single train: the period
(3600 s) stretches if the round trip doesn't fit.

API for people and tests: `NextDoorsOpen(stop, dir, after)`, `RideSeconds(a, b, dir)`, `GetBoardingPoint(stop, slot)`,
`GetStopEntrance(stop)`; `ALyudTrain::GetSeat(i)` (the seat's frame: origin on the floor under its front edge, X the way
the sitter faces), `GetDoorPoint`, `IsInside`; `OnTrainEvent` (Depart, Arrive, DoorsOpen, DoorsClose, Appear, Vanish).

Console: `lyud.Railway 0|1|2`, `lyud.Railway.Report`, `lyud.Railway.Next <stop> [dir]` (moves the railway's clock so
the doors open there in 20 s), `lyud.Railway.Clock <s>`.

## The train

Two 16 m cars (`rail_kit.py`): cream over deep green with an orange belt, a flat cab front with two round headlamps low,
red tail lamps over them and a lit destination box, a diamond pantograph on car 1's roof, Showa lantern vents, two
doorways a side (clear 1.20 x 2.15 m: the character standard's 1.08 x 2.10 at least), wine-red moquette benches along
the walls (46 seats), stanchions, straps, a luggage rack, ceiling fans and fluorescent lamps; the cab's desk behind a
partition. The game swaps the glass and the lamps for its own materials: the cabin lamps glow warm from dusk (three
point lights a car, brighter again in full dark so the lit windows read from out on the water), the leading cab's headlamps light and its beam reaches ahead in the dark, the trailing cab shows
red. The doors on the platform side (south) slide open at the halts.

The player walks in through an open door and rides: the car carries the pawn (as the cable car's cabins do); while the
player is aboard the train stays drawn even out in the haze.

Sounds: the motors' whine pitched with the speed, the rumble of the wheels, *ta-tan* over every rail joint (25 m), the
horn coming out of the tunnel and leaving a halt, the doors.

## The Yellow Arrow

«Жёлтая стрела» / Yellow Arrow / 黄色い矢: the line's rare branded train. Each game day the first departure at or after
`train.yellow_arrow_departure` (railway.json, 25200 s = **07:00**; < 0 never) is the Yellow Arrow: the same two cars,
repainted in code (`ALyudTrain::ApplyLivery`: the kit's slots `RL_cream` and `RL_green` on the body, the trim and the door
leaves take glossy signal yellow `arrow_yellow`, the belt `RL_orange` a deep blue band `arrow_band`, palette in
`RailMaterials.cpp`); every other run keeps the everyday cream and green. The paint changes only when the flag does,
while the train lies in the tunnel. Outbound it opens its doors at the beach halt at ~07:01.
A random encounter besides: any other run is the Yellow Arrow by `train.yellow_arrow_chance` (0.02: about one run in
fifty, ~0.45 a day), decided by a hash of the run's departure, so a run is the same colour on every machine and load.

- Timetable: `FTrainState::bYellowArrow`, `RunStart`, `FRun::IsYellowArrow(runStart)`, `IsYellowArrowHour(runStart)`, `FRun::NextYellowArrow(t)`;
  `FLyudTrainInfo::bYellowArrow`; `ULyudRailwaySubsystem::NextYellowArrow()` / `NextYellowArrowText()` ("07:00");
  `ALyudTrain::IsYellowArrow()`. `lyud.Railway.Report` marks it and prints the next departure.
- Console `lyud.Railway.YellowArrow 0|1|-1`: by the timetable, every run (trailer shots, screenshots), never.
- Quest events (`ULyudRailwaySubsystem::WatchYellowArrow`, four looks a second while it runs): `yellow_arrow seen` once a
  run (out of the tunnel within 700 m of the camera and in front of it, or the hero aboard; as a bird too) and
  `yellow_arrow ride` once a run (seated on it while it runs between halts). They start and finish the side quest
  `yellow_arrow` (quests.json; reward 10 roubles and a train ticket; dev jump: teleport `yellow_arrow_halt` at 06:56) and
  write the diary's day pages (topics `yellow_arrow_seen` once ever, `yellow_arrow_ride`; tools/daylog/content.py).
- Aboard, the announcer names it: `rail.announce.next_arrow` (tools/rail_passenger/passenger.py).
- Test: `tools/railsim/run.sh test` (the 07:00 run every day, the rare others at about the chance over a year, NextYellowArrow, the beach stop).
- Told before he sees it: the timetable boards (`look_timetable`, `city.look.timetable.6`, in turn with the others), the town
  paper's line of the weekday on Tuesday to Thursday (`paper.rail.arrow.tue|wed|thu`, `tools/paper/strings_src.py` WEEKLY;
  the first game day is a Tuesday, so the first issue has it) and the evening greetings 18-22
  (`[greet_evening_train]`, tools/barks/lines/01_greetings.txt, text only).
- Not yet: its own quest line (Dima: a unique quest later), a name board on the cars.

## The water and the gulls

`ULyudTrainWake`: at each wheel the sea is sampled; where the surface stands over the rail head (`bIsSea`, still-water
depth over the bank > 0, the waves' surface within 6 cm of the rail or over it) the wheel throws spray to both sides
(droplets fly and fall back as small foam), the bank's flanks shove rings of foam outward that spread and thin away, a
foamy trail of patches lies along both flanks behind the last wheel, widening and drifting off, and a hiss of water
follows the front bogie. Foam is lace, never a solid sheet: each ring and patch is a mesh of little irregular flecks
built in code (a broken annulus with gaps; a disc denser in the middle), turned at random per instance. Off the water (the beach, the island, a low tide) nothing. Only within 250 m of the camera.

Gulls (the bird species' own `ABirdActor` herring, black-headed and common gulls) gather over the last car while it
runs through the water by day: they hang in slow figure-eights behind it, glide with a few wingbeats now and then, call
(the species' own calls), and peel off and climb away when it stops or leaves the water.

## The level crossing

Where the beach path crosses the line by the tunnel's mouth: a post either side (yellow crossbuck, two red lamps that
blink in turn, the bell), barriers that come down across the path, a yellow plate `rail.sign.caution` in the player's
language (ru «Осторожно, поезд», en «Caution: train», ja «列車に注意»), rubber decking over the rails and timber ramps from
the sand. It warns 25 s before the train's front reaches it, the barriers come down 5 s into the warning (8 s to
fall), and everything stops when the tail has cleared it. The bell is the anime *kan-kan*: a struck electric gong
twice a second (synthesized).

## The halts

A timber deck on piles (3.2 m wide, 1.10 m over the rails, its edge 1.55 m from the centreline, a white edge line),
built in code (`ALyudRailTrack::BuildHalt`, one mesh per halt): planks across 1 m bays, dark fascia boards boxing in
both long edges and the ends, two stringers under the boards, a headstock across each pile pair every 3 m (a collar on
each pile under it) and, where the piles stand more than 0.6 m out of the water or the sand, a cross brace between
them; at the back a railing of square posts every 1.5 m, a flat handrail, a mid rail and a kick board. A small wooden
shelter open to the track (`rail_kit.py` `shelter()`: four posts with knee braces, a corrugated tin roof leaning back
to a gutter and a downpipe, lapped weatherboard held by battens, a small window in each side, a slatted bench on
brackets with a backrest rail, a framed timetable board), the nameboard (a black-framed board on square white posts;
the halt's name big, the neighbours either way: `rail.stop.*`, a widget in the player's language), two lamp posts lit from a little before sunset (a square post,
a bent iron bracket with a brace over the track, a dark green enamel shade white inside, a bare warm globe; the far one
kept clear of the shelter). The posts and shades are part of the deck's mesh, both globes one glowing mesh. The beach
halt's ramp comes down to the beach path by the crossing, the island halt's to the island's levelled ground; their
railings carry the deck's down (square posts, a flat handrail, a mid rail).

**Weathered** (2026-12-23): years of salt, gulls and feet, all in the material and the vertex colour (no textures, no
geometry but each tall pile cut in two lengths). `BuildHalt` paints the deck's mesh (`FLyudMeshKit::VertexPaint`, once at
build: R grime, G 1 - rust, B 1 - worn paint, A 1 - droppings; white = untouched) by where each vertex sits: the
posts' feet dirty, the bolts of the headstocks and the railing weeping dark iron stains down the timber, the fascia's top
edge kicked bare, the handrail and the lamp caps the gulls' (spots on top, runs down the sides), the lamp brackets rusty,
the green enamel shades chipped to black iron with a rust halo, sooty inside, the white edge line scuffed. Its slots
are `wx_<paint>` / `wxt_planks` (`RailMaterials.cpp`): the masters `M_RL_Weather` / `M_RL_WeatherTex`
(`unreal/scripts/make_railway_materials.py`, the HLSL in `railway_weather_hlsl.py`, checked on the CPU by
`tools/railsim/weather_check.py`) add from the world position the boards worn pale in a patchy lane 0.3..1.7 m in from
the edge where people wait (each halt's deck its own instance over `wxt_planks` with its `Deck` line, `ALyudRailTrack::DeckMats`), grime along the railing's foot, and the piles' tide marks from `MPC_LyudWeather` Tide (a
salt line over the splash zone, dark wet timber, green weed down to the water, mussel-dark under it; it follows the
tide). The shelter and the nameboard carry the same channels from `rail_kit.py` (`weather_colours`: the baked shade,
the tin roof's rust running to the gutter, the bench slats rubbed pale, the posts' feet, the board's frame chipped, gulls
on the caps and the roof), their `RL_*` paints put on `M_RL_Weather` by `LyudRailMat::Weather`. The ticket box
(`WeatherTicketBox`, its colours are its vertex colours) gets grime rising from the deck, a rusty foot, a sun-faded lid
and hand-greyed face. The Low material quality draws the plain paints; before the masters exist the game falls back to
the old ones.

Look without the engine: `python3 blender/railway/halt_preview.py OUT [--old | --plain] [platform|shelter|from_sea|lamp|
ticket|rail|shade|piles]` (pip `bpy`, Cycles on the CPU): the kit's shelter and nameboard on a deck rebuilt there to
`BuildHalt`'s measures and paints (keep the two in step: `paint_deck` is `VertexPaint`), the weathering ported to
Blender nodes (`--plain`: without it), and the shelter's glitch check.

## People on the train

The Academgorodok's residents ride it (docs/people.md): they walk to a halt's ramp, up onto the deck to a boarding
point (`GetBoardingPoint`), wait facing the track (asking the timetable again every 10 s, so they follow
`lyud.Railway.Next`), get in when the doors open and are shown seated on a free seat of the car while the train is
drawn; at the other halt they get off and go down its ramp. Checked offscreen (`RAILTEST_ONLY=riders`): two residents
ordered home from the island on Tuesday 10:41 wait at the island halt, take the 10:47 back, sit in the car (seen inside
and through the windows) and come out at the beach halt by the crossing.

## The inside

A Showa local of about 1958 (the car's plate: モハ 1958, Nippon Sharyo): oiled plank floor along the car with studded
black rubber across each doorway and an aluminium sill plate; wine-red moquette long benches with rounded fronts, one
cushion a seat with stitched seams between them and the backs in panels of two or three, a backrest leaning 9 degrees,
louvred heater grilles under them, varnished end screens with a rounded cap, a padded armrest and a bent chrome rail;
mint melamine ("decora") walls, a cream riveted steel ceiling; varnished window sills and frames, the two-part sash's
meeting rail with its chrome latches, beige roller blinds (some pulled part way); a luggage rack of chrome rods on
brackets with a few things left on it (a leather suitcase, a furoshiki bundle, a string bag of oranges, an umbrella,
a hat box, a newspaper, a canvas rucksack, a rod case, a parcel tied with string); white straps on two rails hung from
the ceiling on chrome hangers (a band round the rail, a clip, a ring in line with the car); fluorescent fittings in two
rows following the ceiling's curve, opal prismatic diffusers, chrome end caps; caged ceiling fans, louvred vents along
the crown, two loudspeakers; over each doorway the door engine's cover, aluminium angle round the opening, an
emergency call box with a red pull by each door; coat hooks on the piers between the windows; the cab's partition up
to the ceiling's curve with a window either side of its doorway (the passengers watch the line ahead; the desk with the
controller, the brake valve and three gauges behind), the line's map over its door, the conductor's hook and a fire
extinguisher on its bracket; the gangway end with a varnished door frame, two small end windows and the sliding
gangway door (varnished wood, its own window) parked open against the wall.

Shade: the train moves, so it is out of Lumen and its inside casts no shadows; `rail_kit.py`'s `bake_ao` bakes
ambient occlusion (rays from every face corner against the car's own pieces) into the inside's vertex colour, and
`M_TR_Surface` multiplies by it where `VertexAO` = 1 (`ALyudTrain` sets it on its own textured surfaces; every other
mesh keeps 0). The floor's top is a 0.45 x 0.3 m grid so the shade can darken under the benches and along the walls.
Preview without a GPU: `python3 -c` with pip `bpy` or Blender, `-- --preview <dir> --cycles --inside` (Cycles on the
CPU; seated eye across, to the cab, to the gangway, a rack, the ceiling, the aisle).

Textures: one Higgsfield grid of nine swatches (`design/railway/textures/gen/grid_b.png`, pinned in `grid_b.json`)
through `tools/railway_textures.py` (the glossy ones deglared, laminate and sheet softened) -> `T_RL_<name>_{C,N,R}`;
the kit's slots `tx_<name>` carry metre UVs and get `M_TR_Surface` in the game (`LyudRailMat::Dress`).

Print: twelve advertisements (the beach, the cable car, the ATON club, the kiosk, the bakery, amber, the starlings, the
Academgorodok's lectures, sprats, a radiogram, the sea festival, the Fuji bathhouse) as hanging posters over the aisle
(two back to back on each of four hangers) and framed cards over the racks; the line's map; stickers (mind your
fingers and don't lean on the doors, priority seats on the end windows, no smoking, the emergency call); the number
and maker's plates. The pictures are a wordless Higgsfield grid (`design/railway/ads/gen/ads_a.png`); every word is
typeset by `tools/train_ads.py` from the string tables (`poster.train.*`, `sign.train.*`; fonts Dela Gothic One and
M PLUS 1p, OFL) into one 4096 atlas per language (`textures/localized/<lang>/train_atlas.jpg`,
`design/railway/ads/atlas.json` for the UVs), shown in the player's language (`LyudRailMat::Print`).

Glitch check: `blender/railway/kit_lint.py` runs in every kit build (`KITLINT` lines; `-- --strict` fails on any):
same-facing faces closer than 2 mm and overlapping (z-fighting), textured faces without UV area, stretched metre UVs,
squashed prints. The car is checked assembled (body, glass, trim, inside, the shut leaves); every print is a thin box
standing clear of its surface. Look at the result too: `RAILTEST_ONLY=inside` (the aisle, benches, the cards over the
racks at a grazing angle, a poster, the door stickers, both ends, a blind, night).

Riding: the cars move in the train's own pre-physics tick and the player's character ticks after it, so standing on a
car's floor CharacterMovement's movement base carries the player; only off the floor (a jump) does the train move
them itself, never both (`RAILTEST_ONLY=ride`: a standing player drifts under 2 cm over a kilometre's run).

Sitting: on any free seat (not one a resident sits on), looking at it from within 1.4 m, E (prompt `ui.train.sit`)
sits the hero down (`AHeroCharacter::SitOn`: no walking, no collision, kept on the seat's frame each frame after the
car moves; `HandReach::ApplySit` puts the body on the cushion: hips back, feet under the knees, hands on the thighs);
E, a step or Space gets them up a step forward. Between the cars: the coupled ends have the gangway's 0.9 x 2 m door,
the gangway a floor plate and side walls (carried by the car ahead), so one walks through, running or not.
`RAILTEST_ONLY=seat`: sit, ride (drift 1.9 cm), stand, walk through to the first car while running.

Sound: the running gear's loops and the horn, joints, doors and gulls have their own attenuation (heard ~500 m, the
horn ~2.5 km) and are muffled to 6 % for a listener indoors (`ULyudSoundscapeSubsystem::GetOutdoors`); the loops stop
when the train is hidden (in the tunnel, under the club).

## Riding as a passenger

Backlog item 21. `ULyudTrainPassenger` (`Public/Railway/LyudTrainPassenger.h`), rules in plain C++ `Private/Railway/RailTicketModel.h`,
data `Content/Railway/passenger.json` and words `Content/Localization/rail/` from `tools/rail_passenger/passenger.py`
(checks: `tools/railsim/tickets.sh`).

- **The ticket box**: one on each halt's deck against the railing, 4.5 m before the halt's middle (between the nameboard and
  the shelter), built in code from the public spaces' kit (`CityKit`, `M_CityProp`, one mesh: an iron foot, a green pedestal
  and cabinet with a rounded lid, the cream face in a chrome frame with a lit price strip, the coin slot on a chrome plate,
  three brass buttons, the ticket's mouth over a chrome lip, the coin return cup, an amber lamp with an iron hat). Facing it within 1.7 m: `[E] Купить билет — 5 ₽`; E pays and a
  `rail_ticket` goes into the pocket (a card Edmondson ticket, one ride).
- **The conductor**: once the doors have shut and the train has left a halt (12 s later), the day's conductor walks down the
  car's aisle from the end farther from the hero (a shared crowd body, `ANpcBody`, along the line's centre at the floor) and
  stops a step short of them: "Ваш билет?". Then the check (`FModel::Check`): a ticket is punched (`ticket_punch`; it becomes
  `rail_ticket_punched`, a keepsake), one punched this ride is waved on, no ticket gets a stern word for the conductor's first
  `warns` rides of the game, then the 20 ₽ fine, or (not enough money) the order to get off at the next halt. Then back the
  way they came and out. Three conductors, one a day by the day's number: Auntie Valya (one warning, warm), Timofeich (fines
  at once, curt), Sato (two warnings, apologetic). Without their model loaded the conductor is a voice in the subtitles.
- **Announcements** in the car (subtitles, the screen-style page): the doors closing, the next stop on leaving a halt, the halt on
  arriving (a chime), the end of the line at the beach inbound.
- Saved (`TrainPassenger`): rides without a ticket (each makes the next check stricter) and tickets punched.
- Console: `lyud.Rail.Conductor` (the conductor to the hero now, inside a car), `lyud.Rail.Passenger`. Dev action
  `rail.conductor` (Transport).
- Open: the two ticket icons (`icon_rail_ticket`, `icon_rail_ticket_punched`), Mac shots on the train; a look-out view from a
  window seat (the seats face across the car: the sea is seen through the far windows).

## Open

- The landscape hole at the mouth needs a scene rebuild (`build_scene01.sh`) in a checkout to show.
- The wheels' foam is lace meshes of flecks and droplets; a real water simulation (a wake in the sea's own surface) is open.
- Gulls are actors of their own near the train (not birds of the bird life's simulation).
- The train is one set on a single track; a passing loop at the island would allow two.
