# The cable-car metro of Lyudmilovsk

Cable cars instead of a metro: lines of ropes over the town, stations high on towers with a lift and a stair down, egg-shaped
four-seat cabins (people really ride inside them) that only run when somebody needs them and go home to their depot after. Built 2026-10-25 (worktree
`transport`, branch `wt/transport`). The skill for working on it: `.claude/skills/transport/SKILL.md`.

## The look

A 1960s retro-futurism: Soviet space-age modernism (VDNKh's Kosmos pavilion, Ostankino, the Vorobyovy Gory chairlift,
Chiatura's cabins) crossed with American Googie (Disneyland Skyway, Seattle 1962, the Palm Springs tramway, LAX's Theme
Building). One family language: ivory enamel and concrete, an amber-orange belt, chrome, terrazzo, mosaic. Concepts and the
references in `design/transport/concepts/` (`sources.json` pins every generation; `.jpg` previews committed, the 2K PNGs local).

- **Cabins**: an ivory egg with the amber belt, a panoramic glass band, a door with a porthole, a hanger arm to a twin-wheel grip,
  an amber roof lantern; two facing benches inside (4 people). Every cabin has a number and the name of a bird (the Sun line's
  are land birds, the Sea line's sea birds): `transport.cabin.c01..c12`.
- **Stations**: one tower family, each with its own crown: Aton the swept wing (on the hill, no tower), Akademgorodok the
  ribbed dome, Zenith the flying saucer (the change), Polar Star the star spire, Lighthouse the amber lantern, Amber Shore the
  parabolic arches, Horizon the folded roof.
- **Pylons**: an ivory rocket mast with amber bands and four splayed feet; at corners an A-frame lattice with a curved
  deflection sheave and a golden star.

## The network

| Line | Stops | Depot |
|---|---|---|
| 1 Sun (amber) | Aton (club) → Akademgorodok → Zenith → Polar Star | Polar Star |
| 2 Sea (teal) | Lighthouse → Amber Shore → Zenith → Horizon | Horizon |

Authored in `unreal/Lyudmilovsk/Content/Transport/network.json` (map frame of `tools/world_map.py`: metres, X west, Y north):
stations (where, the deck's height over the map's zero or `"ground"`, the crown style, the place on the route diagram),
lines (stops in order, corner pylons between two stops as `"via"`, the depot), the cabins, the club's route board.

`python3 tools/transport.py` resolves it against the terrain (`terrain.ground_z`) into `network_built.json` (not committed: each checkout makes its own from its terrain); **run it after any
change of the relief, the map or the network** (build_scene01.sh does, after the terrain):

- A station's deck stays at its fixed height; the lift and the stair are as long as the ground under it leaves (raise the
  ground: shorter lift). A deck that would come within 4 m of the ground is raised (reported). `"ground"`: the platform 3 m
  over the hill on a short stair (Aton).
- A station on two lines has a level per line, 6.5 m apart (Zenith); the lift serves the ground and the top deck, the stair all.
- Pylons appear where the sagging rope would come within 9 m of the ground (less near a station on the ground) or a span is
  over 240 m, as tall as needed (8..45 m). Corners are pylons where a line turns.
- Each line is one loop of rope: out on one track (9 m apart), round the last station's wheel, back on the other. Cabins stop
  5.5 m past a through station's centre, 2.5 m before an end station's wheel; the stair and lift stand in the middle (an end
  station: 7 m from the wheel).
- `--plot map.png` draws it; `--check` fails on any problem.

The map uses it too: `world_map.STATION_UP/DOWN` (Aton, Akademgorodok) come from network.json, `world_map.cable_car()` from
network_built.json (stations and pylons are kept flat and free of trees). The old placeholder cable car in world_mesh.py is gone.

## The game

`ULyudTransportSubsystem` (Public/Transport/LyudTransport.h) starts by itself in Lvl_Scene01 (`lyud.Transport 0` off, `2` in any
level), reads network_built.json, builds everything in code (`ALyudCableway`: instanced kit and the hi3d meshes, so nothing is
placed in the level), spawns the cabins (`ALyudCabin`) and runs the network:

- **Simulation**: plain C++ `Private/Transport/CablewaySim.{h,cpp}`, run outside the engine with `tools/transportsim/run.sh test`.
  A trip (`Travel(who, from, to)`) plans one or two legs (a change at the shared station), puts the rider at the stop, and the
  dispatcher sends the cabin that gets there soonest: one parked at a station, one already going that way with room, or one
  out of the depot (it waits for a clear rope). Cabins stop only where someone gets on or off, run 6 m/s with people and
  11 m/s empty, slow to 3 m/s through stations, keep 28 m apart, dwell 14 s (longer while someone stands in the door). With
  nobody to carry they wait 90 s and go home; one cabin may wait at each line's far end. Nobody asking: nothing moves.
- **Player**: at a station's call panel (E) the route diagram opens; click where to go. The board over the panel shows each
  way's wait ("cabin in 2 min", or "on call ≈ 3 min" when none is coming). Walk in when the doors open; the cabin's board
  says where it goes and the next stop; announcements (voice + a note) on the way; walk out at the stop. Staying aboard: it
  carries you on to the next station. The lift: stand in it a moment and it goes; it comes when you wait at its door.
- **People** (UPeopleLifeSubsystem): their ride between the valley and the club's spur is a real trip now (`PeopleSim`
  `RideHook`/`EndRide`); they wait on the platform and sit in the cabin, then walk on from the other station.
- **Boards**: the enamel route board by the club's exit (E: the diagram, cabins live), each platform's wait board, the
  station's name over its entrance, the cabin's number and name on its sides; the map tab (M) draws the lines, stations and
  moving cabins.
- **Sound** through `ULyudSoundscapeSubsystem` (`PlayEffect`, `AttachLoop`, `PlayVoiceAt`): the cabin's motor while it
  moves (the player's own wandering a little in level), the grip clacking over each support it passes (`cabin_sheave`,
  `SupportTrains`), doors, the station chime, the lift; aboard, the cabin is a small glass box for the steps, the ring
  and the rain (`SetPlace`); voices `line.transport.next_<station>.1`, `arrive_<station>.1` (speaker
  `transport` in localization/voice.json).

- **Motion**: every free span of rope between supports (`network_built.json` `spans`) moves: its first two modes up and down
  are springs loaded by the cabins on it (a cabin sags its span ~0.6 % of its length, more with people aboard), the first
  sideways by the wind (`ULyudWindSubsystem`); periods of several seconds, lightly damped. The cabins hang from the moving rope
  and swing on their hangers (back as they pull away, forward as they stop, sideways in the wind, under 5 degrees). Ropes
  within ~900 m of the viewer are redrawn every frame. (`FNetwork::StepMotion`, `RopeOffset`; tested in transportsim.)
- **Vestibules**: at the foot of every station a glass pavilion round the stair and the lift, built in code and furnished by
  hand: double doors (`ALyudDoor`), the ticket kiosk, benches, the live route diagram (E: pick where to go), a mosaic of the sun
  over the sea, a station clock with the game's time, lamps, a rubber plant or a monstera (`AProceduralPlant`) in a pot, a bin;
  the station's name over the door.

Console: `Transport.Report`, `Transport.Goto <station> [vestibule|platform|outside]`, `Transport.Ride <from> <to>` (the player onto a platform, a cabin called), `Transport.Call <from>
<to> [who]`, `Transport.Diagram [station|close]`, `lyud.Transport.Speedup <x>`.

## The cabin

The hi3d egg is made a room people really ride in by `blender/transport/cabin.py` (run by `optimize.py -- cabin`, no new
generation). Nothing is cut out of the generated triangles themselves (after decimation they are big, crooked and
coloured by a texture that doesn't follow them: cutting windows by texel colour per triangle gave ragged edges and
shards inside):

- **A clean shell**: a sphere round the room's middle with every vertex moved along its ray onto the generated model's
  outer skin (rays from outside in), even quads, scaled to 4.46 m so the standard door fits under the roof. The
  model's colour and relief (trims, seams, handles) are **baked** onto it from the full 300k-triangle original
  (Cycles, selected to active: `cabin_color` + `cabin_normal`, 2k).
- **A real wall**: the shell solidified 4.5 cm inward, closed; its inner face the vinyl lining (`TX_CabinWall`).
- **Windows**: where the generated texture is window (dark, dull texels), grouped into windows, each outlined smoothly
  (convex outline, rounded, inset 2 cm) and cut through the wall with an exact boolean; the reveals are chrome
  (`TR_Chrome`); the glass (`TR_Glass`) is the hull's own surface half a wall in, cut to the same openings (only the skin is kept: the
  intersection of the closed egg with a prism is a solid, whose prism walls once stood in the room like boxes), both ways.
- **The door**: a 1.10 x 2.12 m opening (`CharacterStandard`) with rounded top corners on the door painted in the
  texture (found by its frame stripes), cut the same way; the leaf (`SM_TR_CabinDoor`) is the same outline
  intersected with the wall, so it fits the opening exactly; it steps out 8 cm, then slides 1.14 m back along the side.
- **Textures inside**, no generation: procedural materials baked in Blender into colour + normal images on their own
  UVs (`TX_CabinWall` cream vinyl lining with panel joins, `TX_CabinFloor` terrazzo, `TX_CabinSeat` pleated amber
  leatherette, `TX_CabinBench`, `TX_CabinDoorIn`); the game keeps `TX_*` materials as imported.
- **Fittings** (`trim` in cabin.py, after real cabins: glass held in a rubber strip in its frame, benches at the
  ends, grab rails, a moulded ceiling with the light and the vents): a black rubber gasket round every pane and a
  chrome surround on the wall round it, the same surround round the door with a chrome handrail on each jamb, a
  chrome threshold and a ribbed rubber mat, the door's own handle, an amber belt moulding round the wall under the
  windows, black rubber skirting, an ivory oval ceiling panel with an amber rim, a saucer lamp and two vent grilles;
  the benches on chrome sled frames with armrests and a head roll.
- **Plates**: the number and the bird's name on both sides lie on the hull (kit.json `sockets.plates`: where and
  which way, from rays onto the clean shell), the cabin's board over the door inside on the wall.
- **Own kit**: the cabin's parts are `design/transport/game/cabin_kit.glb` (written by `optimize.py -- cabin`),
  imported on their own into `/Game/Transport/Meshes/cabin_kit` (`TR_KIT=cabin`, run by import_transport.sh when the
  file exists); `LoadMesh` looks there first; pack.py leaves `SM_TR_Cabin*` out of transport_kit.
- **Door in play**: a cabin waiting at a station (idle) stands open; E at a cabin's door opens or shuts it like any
  door (it comes before the call panel at the same spot; a shut idle cabin stays shut, a shut dwelling one may go
  when its dwell is over: `FCabin::bShutReq`); E inside, away from the door, opens the route map to pick where to
  go. The route map closes on E, Esc, a click anywhere outside it, or its ✕.
- **Riding** (2026-10-29, smooth): the cabin follows a smooth curve through the rope's points (cubic Hermite in
  S, `FLine::At`; the straight pieces between the sag's samples kinked its path every ~9 m), its acceleration eases in
  and out (`FParams::Jerk` 0.9 m/s³, `FCabin::Acc`), it slows for bends (`FParams::Lateral` 0.6 m/s², looking 48 m
  ahead: the end wheels), brakes on a gentler profile (60 % of the deceleration), and a cabin sent off from an open
  stand shuts its doors first. It swings on its hanger as a pendulum: back and forth from that acceleration,
  outward in a bend, sideways in the wind. Checks: transportsim (the grip's acceleration under 4 m/s², ~3.5 only
  slowly round an end wheel) and test_cabin (the cabin's acceleration per frame in the game: median ~0.3, 99 % ~2 m/s²).
- **Seats**: E at a free seat inside sits the hero on it (`AHeroCharacter::SitOn` on the cabin, as on the train),
  carried with the cabin and its swing; E, a step or Space stands up. `Transport.Sit [k|up]` for tests.
- **Posters**: two route diagrams on the inside wall where a 0.56 x 0.315 m rectangle lands on wall only (found by
  rays in `poster_spots`, kit.json `sockets.posters`); the game draws them live (`SLyudTransitDiagram`, the player's language).
- Inside (`SM_TR_CabinInside`): a terrazzo floor fitted to the hull, two padded benches facing each other at the ends
  (fitted by rays, wide enough for two each), a ceiling lamp, chrome grab rails. The hanger, arm and roof lantern stay
  the generated mesh, decimated (`SM_TR_CabinHanger`), the arm bent so the grip is plumb over the floor's centre.

Every part has its origin on the floor's centre under the grip (rope along X, door on Blender +Y = Unreal -Y, the left of
the way it goes). `kit.json` `cabin` holds what the game needs: `grip` (rope over the floor, 4.01 m = `network.json`
`rope_over_deck`, keep them equal), `door` (x = +0.47 m ahead of the centre, clear size, `sill_y` 1.007 m = the hull at
floor level by the door, slide, out), `sockets` (four seats with their facing, lamp, board, name plates), `collision`
(floor, walls round the room with the door gap, lintel, roof, benches: invisible boxes in `ALyudCabin`). The platform
side of this (island edge 3.43 m from the station's centre, nothing over the deck between 3.13 and 3.43 m, stop marks
at the door) is in the platform spec. Budget: shell ~22k triangles with its wall and glass, door 1.2k, hanger 1.4k, inside 0.7k;
2k colour + 2k normal. Check: `TR_DEBUG=<dir>` saves `cabin.blend`; `SCRIPT=test_cabin.py
unreal/scripts/test_transport.sh` walks the player in through the door, rides, walks out.

## Station layout v2: the vestibule on its own tower (2026-10-26)

Dima (2026-10-26): a station is its unique vestibule up at the platform's height, on a tower in the same style with the
lift and the stair inside, and a compact boarding platform built into the vestibule. (v1.1, the vestibule on the ground
beside the line with a gallery under the track, is gone.)

```
   track ==\                                        /==  the two ropes spread round the vestibule (track gap G)
            \=====[ edge  .. stop ..  edge ]=======/       boarding edge at y = -(G/2 - 1.05 m)
                  [  terrace   ( room + core )  ]          the vestibule, floor at deck level
            /=====[ edge  .. stop ..  edge ]=======\       boarding edge at y = +(G/2 - 1.05 m)
   track ==/                 ||                     \==
                             ||  the tower: foot, shafts, neck (a kit per style), the lift and the stair inside
                           [door]  the street door at the foot
```

**Station frame** (UE cm): the origin at the boarding floor (deck level) on the line's centre line midway between the
tracks; +X the line's way out, +Y right of it, Z up. `SM_TR_Vestibule_<Style>` is authored in it (Blender (x, y, z) m ->
UE (x*100, -y*100, z*100)).

The vestibule (blender/transport/vestibules.py, our own clean model; hi3d only the shape and the bake source):
1. Turned so the line runs across its narrowest way (no longer than 22 m along X); the terrace gets a straight
   **boarding edge** along each track at y = +-(G/2 - 1.05 m), edge_length long, a tactile line along it, the railing
   0.45 m in and open over the stop zone (4.5 m + 1 m each side round `stop_x`, put where both edges are clear of
   canopy feet). Nothing above the floor within 1.35 m of a track's centre.
2. The **tower's core** comes up through `floor_hole` (5.2 x 5.2 m) on the line's axis at `tower_x`: in the middle of
   the hall (all seven now: the small rooms were made 5.4 m in radius for it), the lift door and the stair landing
   facing `core_exit`. The core's own walls stand in the hole (the procedural part).
3. The hall: 20 cm walls, windows, the Double door hole(s) (`doors`), floor, ceiling; at most 16 m tall.
4. Collision complex as simple; slots: baked outside (slot 0), `TR_Glass*`, `TR_Interior*`, `TR_Terrazzo`, `TR_Chrome`,
   and the tiled surfaces `TR_Tx_<Concrete|Enamel|Amber|Mosaic|Tactile>` on metre UVs (KitMaterials: -> `tx_<name>`).

The tower kit (blender/transport/towers.py, called by vestibules.py; clean meshes, metre UVs): per style
`SM_TR_Tower_<Style>_Base` (a stepped podium, three 15 cm steps round the tower, its origin on the ground, its top at
`base.h` 45 cm, a `skirt` 2 m into the ground), `SM_TR_Tower_<Style>_Foot` (3.5 m, on the podium's top, the street
door, a Double hole on `tower.door.side`, between the style's fins), `_Shaft3` and `_Shaft1`
(stacked, largest first, never stretched), `_Neck` (1.5 m, flares out; its top is the vestibule floor's underside at
-60 cm). Every piece's origin is on the tower's axis at its own bottom; inside a clear zone of `tower.clear`
(5.26 m square; the circle styles 7.44 m). Each speaks its vestibule (Dima: expressive, the vestibule's language):
the arches' square shaft stands on four parabolic legs and opens into four corbel arches under the terrace; the dome's
ribbed concrete drum with two rows of portholes, the ribs flaring into buttresses and corbels; the folded plates fan
out at the foot and the top; the lantern's amber-lit glass facets between ribs with amber rings every metre on an
enamel plinth; the saucer's column carries a small flying saucer every 3 m and big ones at the foot and the neck; the
star's eight points run up the shaft and grow into big fins at both ends; the wing's two swept wings. The fins' edges
are amber (the wing's mosaic).

**Zenit**: the saucer's tower carries a second, lower deck for the Sun line (`tower.decks`: `SM_TR_Tower_Saucer_Deck2`,
a 3.5 m piece of the tower with an opening out onto a ring deck at its own `axis_yaw`, `floor_z` -650 under the
saucer's deck, its own `track_gap`, `edge_length`, `stop_x`, `panels`).

`Content/Transport/vestibules.json` v2, per style (UE cm, station frame): `mesh`, `tris`, `height`, `length`,
`track_gap`, `edge_length`, `stop_x`, `panels` ([{at, yaw}], one per edge), `tower_x`, `floor_hole` [x0, y0, x1, y1],
`core_exit` (+x|-x|+y|-y), `core_in_room`, `footprint`, `bounds`, `centre`, `doors` ([{at, yaw, hole}]), `room`
({centre, radius, height, box}), `spots` (kiosk, bench, diagram), `tower` ({foot, shafts, neck: {mesh, h}, clear,
door: {side, hole}, neck_top, decks}).

Checks: `blender/transport/check_vestibules.py` floods a player's walk from the core's exit: the hall, the diagram, the
inside of the door and both edges at the stop must be reached; nothing in a track's keep-clear; 22 m, 16 m.
`TR_DEBUG=<dir>` pictures. The ropes' spread, the stops and the tower's stacking are the procedural part's
(tools/transport.py, CablewaySim, LyudStationBuild.cpp).

## Stations v2: the spread ropes, the tower's core, the gear (2026-10-26)

Each station is its hi3d vestibule at deck height between the two tracks (its two edges the boarding platforms) on a
tower stacked from the vestibule's tower kit; the vestibules' side is "Station layout v2" (blender/transport/vestibules.py,
towers.py, Content/Transport/vestibules.json v2: track_gap G, edge_length, stop_x, panels, tower_x, floor_hole,
core_exit, tower {base, foot, shafts, decks, neck, neck_top, door}). The rest is procedural:

- **Rope** (tools/transport.py): at a station the tracks run G apart along the vestibule's edges (its ends on the
  station's axis at +-edge_length/2, square off the axis); past each end a **convergence pylon** on the way to the next
  support closes them to track_gap at 6 degrees (~70 m out; a normal line pylon, ropes 9 m apart); an end station's
  **turn wheel** is 14 m past its far end (the end frame takes the bend). Stops: the cabin's door (0.47 m ahead of its
  middle) on the edge's stop mark; through stations on both edges, end stations on the arriving edge only.
  network_built.json per station "geo" per line: centre, yaw, gap, edge, length, stop_x, rope, wheel, sheaves (where
  the ropes bend, with their turn). A line served by a deck on the tower (Zenit's Sun line, tower.decks) is centred on
  the tower's axis and takes that deck's numbers.
- **Tower** (LyudStationBuild.cpp): the lift shaft in the middle and the square stair round it; at every stop a level
  side landing where the lift's door and the way out are (the ground: the street door's side; each deck: core_exit, a
  lower deck its core_exit_dir); the core ends at the vestibule's floor with a railing round the opening. The kit's
  modules are stacked to the real height (base on the ground, foot, shafts tallest first, a lower deck at its floor_z,
  neck under the floor), nothing stretched; without a kit, a glass shell of its own. The street door (ALyudDoor Double)
  in the foot on tower.door.side.
- **Gear**: a steel post with an arm and a sheave at each bend at the vestibule's ends (outside the track), the turn
  wheel on its mast, the depot hall past the wheel (DepotAt), the call panels and wait boards at vestibules.json panels.
- **No vestibule yet**: a plain boarding deck between the spread tracks (the same edges, panels, a canopy).
- Checks: `unreal/scripts/test_stations.sh` (views, `Transport.Probe` traces at landings and along the edges, a lift
  ride up on every station); `tools/transportsim/run.sh test`, `tools/peoplesim/run.sh test`.

## Exteriors: the vestibules' outsides dressed (2026-12-22)

The owner: Aton seen from the club's alley was "a plain white box" (the wing's room: a baked box with a ribbon window;
the wings are edge-on from there). `blender/transport/exteriors.py` (pip's bpy in the cloud, or Blender; no hi3d input)
builds `SM_TR_Exterior_<Style>` (wing only for now, 1.65k triangles) in the vestibule's own frame, laid over the room so
the room, its door hole, panes and everything inside stay vestibules.py's: a concrete plinth with a dark drip flashing,
enamel pilasters with square corner columns and mosaic bays, a concrete sill, steel mullions and a transom in the ribbon
window's reveal, the cornice (concrete soffit, amber fascia over the roof slab's edge, parapet, concrete coping), an
amber door surround and a cantilevered canopy (0.95 m, at 2.47 m) over the door, a signboard on the face toward the
approach (-x: the club's alley), four drainpipes with hopper heads, brackets and shoes. Metre UVs, slots `TR_Tx_*`.
It writes `design/transport/game/SM_TR_Exterior_<Style>.glb` (pack.py packs it) and the committed
`Content/Transport/exteriors.json` (mesh, tris, the sign's at / yaw / w in the vestibule's frame, UE cm); the room's
sizes are checked against vestibules.json. `--preview <dir>` renders before/after (Cycles). The game
(`PlaceVestibule`) puts the mesh on the vestibule (complex collision: `import_transport.py`), and BuildStation hangs
the station's own name sign (SLyudStationSign, string tables) on the board instead of the tower's second cross-line
sign (the same number of widgets). The sheave posts' sheaves got a housing (cheek plate the arm comes through, a cowl
over the rim, an amber stripe, a bearing cap; `BuildRopeGear`, all on the post's side above the rope).
Remake: `exteriors.py`, then `pack.py`, then `unreal/scripts/import_transport.sh`. Lint: `lint_mesh.py` on the glb.

## Pylons (our own models, 2026-10-26)

Dima: the hi3d pylons (design/transport/gen/pylon_*.glb) are only the reference; `blender/transport/pylons.py` builds
them clean, one mesh per whole metre of height: `SM_TR_PylonLine_H08..H46` (the rocket mast: a concrete pad with a
2.2 m skirt, four swept fins with amber edges, a tapered plate shaft with amber bands and a ladder, a collar, the
crossarm across the line with a battery of four sheaves on each end, the rope on their tops at the height, a spire with a
red beacon) and `SM_TR_PylonCorner_H08..H46` every 2 m (a braced lattice A-frame, a crossarm with a flat shoe of seven
sheaves on each end the rope bends round in plan, built for a left turn, a golden star). Metre UVs, slots
`TR_Tx_<Plate|Amber|Steel|Dark|Concrete>`, `TR_Glow_Red`, `TR_Glow`; `Content/Transport/pylons.json` says the heights.
`ALyudCableway::BuildPylons` takes the next taller mesh and sinks the extra into the ground, yaw along the line, the
corner mirrored for a right turn.
Round 9 (2026-12-23, the look from the cabin and the ground): the line pylon's crossarm is a tapering box girder with
an end plate and amber edge strips; along it on the ladder's side a grated walkway on brackets with a toe board and an
amber-railed handrail (it stops 1.3 m short of each rope: the cabins' roofs pass there); the sheave battery is a real
one: a balance beam on a pin carrying two bogies of two sheaves between cheek plates, and an amber rope catcher with
upturned ends on the inner side; the shaft has bolted flange rings every ~8 m, an access door in an amber frame at
its foot (+X), the ladder a safety cage from 2.6 m up (hoops every 1.8 m, three straps), the beacon a lightning rod. The corner pylon got a grated walkway with handrails on
its crossarm, gusset plates where the lattice's X bars cross, a cover plate with an amber lip over each shoe of
sheaves. Same seven slots (no new draw); buried bar ends lost their caps, rungs are 4-sided: line 4.3k..9.4k triangles
(was 3.4k..6.8k), corner 3.5k..6.0k (was 3.1k..6.4k); the 27 pylons of the network 158k (was 125k), paid for by the
rope's piece below.
**The rope**: `SM_TR_Rope` (pylons.py `-- rope`, packed into transport_kit) is the haul rope's piece: a unit tube in
the engine cylinder's frame, 12 smooth sides, no caps, 24 triangles (the ~1360 pieces of both loops drew the engine
cylinder with its caps before; `BuildRopes` falls back to it until the kit has the piece). Its paint is greased
galvanised steel (0.26 grey, metallic 0.9, roughness 0.34) instead of near-black, so it catches a line of sun.
**The turn wheel** (`BuildRopeGear`, end stations): a spoked wheel (its rim and dark liner, a hub drum with an amber
band, twelve spokes; it was a solid disc that hid its six spokes) under a saucer canopy on a post from its axle (ivory
plate, amber fascia, 6.2 m across, 1.3-2 m over the rope: clear of the grips, short of the depot's front). `STATIONS=none PYLONS=1 unreal/scripts/test_stations.sh` shoots the corner, a
convergence pylon, the shortest and the tallest from afar and at the head.

## Furnishing, birds, sound (2026-10-26, after Dima's feedback)

- **Halls**: `blender/transport/furniture.py` models the furniture (`SM_TR_Furn_*`: bench, egg chair, tulip table,
  planter, floor lamp, bin, rug, poster frame, sconce, the lift cab's floor / ceiling / wall / door side). `vestibules.py`
  lays it out round each hall's wall (`vestibules.json` "furniture": item, at, yaw, plant, poster), keeping clear the
  way from the core's exit to the door, the stations' own spots and a 1.1 m walk; `LyudStationFurnish.cpp`
  (`FurnishVestibule`) places it: live plants in the planters (`AProceduralPlant`, indoor species, the vegetation rule),
  a pair of egg chairs with a table on a rug, lamps with a warm light, posters.
- **Posters**: six textless 1960s travel posters from one Higgsfield grid (`design/transport/posters/grid.json`, cut to
  `poster_0..5.png`) -> `/Game/Transport/Posters/T_TR_Poster_*`, `M_TR_Poster` (texture parameter `Poster`).
- **Stairs** (`DressCore`): a poster on the tower's wall at every flight, a sconce with a warm light at every turn.
- **Lift**: a new cab from the furniture kit (panelled walls, a mirror, a handrail, a coffered ceiling with a lamp ring,
  brass-framed door sides), its own light; the hum of its motor while it moves (`lift_hum`), its doors (`lift_doors`).
- **Collision and shadows**: the pylons collide (complex as simple, `import_transport.py`); every placed mesh
  (`ALyudCableway::Single`) is Movable so the moving sun casts its shadow.
- **Birds**: `ALyudCableway::BirdPerches` (pylons' crossarms and spires, vestibules' railings and roofs:
  `vestibules.json` "perches") are read by `FBirdPerches` as points, so Q lands a bird on them.
- **Sound**: each hall plays `station_hall` (a quiet room, a clock, a far murmur; from a random point of its loop, 0.3
  of it while the station is shut); while the player is in an open hall the announcements
  (`line.transport.hall_welcome|hall_lift|hall_cabin.1`, ru/en/ja, the transport announcer) come every 2.5 minutes (4 in
  the first and last hour), and when a cabin comes within 90 m, each 1.8 s after its chime (`UpdateHallSound`, from
  `UpdateBoards`; `SoundscapePlaces.h`). The end stations' turn wheels drone (`station_wheel`) within 45 m while the line
  runs (`UpdateWheelSound`). A station is a passage for the music (`SetPassage`).
- Tests: `test_stations.sh` with `COLLIDE=1` (traces into the pylons and the halls' walls) and `PYLONS=1` (the pylons
  from afar, at the head and from above).

## Lobbies: a signature piece in every hall, and the universal vending machine (2026-10-26)

Dima: every vestibule gets its own feature and is made cosy. The halls were furnished first (see "Furnishing"); the lobbies
sit on top of that. Real lobbies in stations and airports hold a few repeating things: a showpiece you remember the place by
(a chandelier, a clock, a pendulum, an aquarium, a fireplace), a place to eat or drink (a coffee bar, a tea urn, a vending
machine), something to read or buy (a news kiosk, a souvenir case), warm light, seats. Each hall has one showpiece and one
machine:

| Station (style) | Showpiece | Vending machine (`lobby.json` stock) |
|---|---|---|
| Aton (wing) | **Coffee bar**: counter, espresso machine, cups, three stools, pendant lamps, steam | `coffee`: coffee, tea, pie, biscuits, chocolate |
| Akademgorodok (dome) | **Foucault pendulum** from the apex, a 6 m wire, its plane turns with the game's day (sin 55 deg) | `press`: magazines, paper, postcards, badge, amber charm |
| Zenit (saucer) | **Sputnik chandelier**, 24 glowing globes, turning slowly, over the hall's middle | `drinks`: water, four sodas, bird feed |
| Polarnaya (star) | **Tiled stove** with a flickering fire and a brass samovar on a stand | `tea`: tea in a cup holder, sweets, biscuits, seeds, pie |
| Mayak (lantern) | **Lighthouse lens** hung in the lantern, turning once in nine seconds, two beams across the glass | `cold`: ice cream, water, sodas |
| Yantarny bereg (arches) | **Amber case**: a lit honeycomb of amber glass, raw lumps, a great chunk | `press` (the souvenir kiosk) |
| Gorizont (folded) | **Aquarium**: perch loops, bubbles, a blue back light | `snacks`: chips, chocolate, biscuits, sweets, seeds, pie, feed |

- **Data**: `Content/Transport/lobby.json`: `stock` (a preset = list of slots) and `layout` (per vestibule style which furniture record
  becomes which piece, and the hall's `centre` piece). `blender/transport/lobby_layout.py` applies it (called by `vestibules.py`
  `furnish()`; `python3 blender/transport/lobby_layout.py` rewrites `vestibules.json` in place, idempotent): the first Bench
  becomes the machine, the egg-chair pair the showpiece, so they sit on the wall where the furniture already found room. The centre
  pieces hang from the hall's ceiling (`room.height`).
- **Models** (our own, Blender, metre UVs, clean boxes and lathes): `blender/transport/lobby_props.py` -> `SM_TR_Lobby_*`
  (Vending, CoffeeBar, Chandelier + ChandelierRod, PendulumBob + PendulumPlate, Stove, BeaconLens, AmberCase, Aquarium, Fish), then
  `pack.py` and `unreal/scripts/import_transport.sh` (they collide as complex, like the furniture). `lobby_preview.py` renders them
  for a look. Material slots the game recolours: `TR_Skin` (the machine's paint by its stock), `TR_Brass`, `TR_Wood`,
  `TR_Glow_Amber / _Fire / _Aqua` (emissive), `TR_Fish`.
- **Game**: `Private/Transport/LyudLobby.cpp` (`ALyudCableway::LobbyItem / LobbyCentre / UpdateLobbies`): spawns the machine
  (an `AVendingMachine` with `Preset`), builds the pieces, lights (warm point lights; the fire flickers; the beacon has two spots), and
  moves what moves, only near the viewer (the beacon from 400 m). The pendulum's plane follows `UGameCalendar::GameSeconds`.
- **Universal vending machine**: `AVendingMachine` takes `Slots` (item, price, count; keys 1-9, any item of the table) or a `Preset`
  from `lobby.json`; with neither it is still the hall's classic drinks machine (the scene's own model, shelves of bottles).
  Delivery is by what the item is: a labelled bottle (`ABottleItem`), bird feed (`ABirdFeedBag`), anything else with a `Look`
  (`ALyudGoodsItem`: pack, flat, cup, glass, bottle, cone; its inventory icon is the picture on its face). The goods lie behind the glass.
- **Goods** (16, each with an icon from one Higgsfield grid, `design/lobby/icons_grid.json`, cut by `tools/lobby_icons.py`; words
  by `tools/lobby_strings.py`): water, coffee, tea, chips, chocolate, biscuits, ice cream, pie, seeds, candy, two magazines, a paper,
  a postcard, a badge, an amber pendant. New item: see the `game-items` skill; to sell it add it to a stock in `lobby.json`.

## Halls v3: a real station hall (2026-11-20)

The front-door layer on top of the halls (the buffet's line and the regulars' usual, the punch and travel card on every desk, Aton's
departures board and lost and found, the dusk lamps with the club's sign) is in [front_door.md](front_door.md).

Dima: "inside the stations it is crude, dark and empty; there is a cafe and nobody to buy from". Each hall is a ring 1.5..2.8 m
wide round the tower's core (the lift and the stair come up through the railed opening in its middle), so v3 dresses that
ring like a real station hall with the town's interior kit (`blender/city/interior_kit.py`, CT_* materials, the picture atlas):

- `blender/transport/halls.py` (pip's bpy in the cloud, or Blender): per vestibule style, from `vestibules.json` and, when the
  vestibule GLBs are at hand (`HALL_VEST=<dir>`; the vestibules.py export), rays at the room's wall (solid / window / door).
  The exit side stays a clear concourse; the attendant's desk at the old kiosk spot; on the other three sides of the core a
  **buffet** (counter with a samovar, cups, a till, shelves and the menu behind, the BUFFET sign hung over, two lamps; at
  Aton the existing coffee bar is the buffet), a **waiting corner** (rows of seats along the wall and one with its back to
  the railing, a rug, a clock, planters) and a **cafe corner** (round tables with chairs, newspapers, a magazine rack, a
  stand-up table by the railing); a wooden wainscot with a brass rail along every solid stretch of wall, posters and mosaic
  panels between the windows, a stone border round the stairwell, a dark band along the wall, a wooden cove with a glowing
  underside round the opening (low halls), pendants over every corner and round the stairwell. The vending machine, the
  signature piece and the route diagram keep their places and are kept clear.
- Writes `blender/export/city/tr_hall__<style>.glb` (built per checkout, not committed: import like a town building,
  `TYPES=tr_hall__wing,... STEPS=import unreal/scripts/import_city.sh` -> `/Game/City/Buildings/tr_hall__<style>/`), the
  committed `Content/Transport/halls.json` (lamps, planters, staff, seats, stands, counter, models) and previews
  `renders/transport/halls/<style>_<n>.jpg` with the vestibule.
- Game: `ALyudStationHall` (`LyudStationHall.cpp`), spawned by `FurnishVestibule` when the hall's dressing is imported (else
  the old furniture stays): the dressing and its hidden collision cores, the lamps (lumens, shadowless, on only within 45 m),
  live plants in the planters, and people only within 42 m (their models loaded in the background from 90 m, the bodies made
  one a frame: docs/perfhunt/hall_1222.md): the barista and the station attendant 6:00..24:00, passengers by
  the hour (rush hours up to 9, at night 0..1) seated (some reading, eating at the tables) or standing at the railing, the
  windows, the diagram, the counter; one now and then leaves and another comes, never in sight. Bodies are townsfolk who are
  "away" (never met in town), each with its pool model as fallback. T at the barista: the buffet (`lobby.json` stock
  `buffet`, title `ui.shop.title_station_buffet`); E at the attendant: the route diagram; both greet once a visit
  (`line.transport.barista|attendant.*`). The old kiosk box, bench box and the grid of room lights are off in a v3 hall.
- Console: `Transport.Hall [station]`, `lyud.Transport.HallPeople 0|1`, `lyud.Transport.HallWalk 0|1` (the walkers round the
  furniture and the people, or the old straight walks), `lyud.Transport.HallWalkDebug 1` (their routes drawn). The walkers:
  `Private/Transport/HallWalk.h`, `tools/hallwalk/run.sh`, docs/audits/people-spacing/station_hall.md.
- Console: `Transport.Hall [station]`, `lyud.Transport.HallPeople 0|1`, `lyud.Transport.HallBodiesPerFrame N` (0: all in one frame).
- **A station that lives (2026-12-22).** `Dresser.life()` (pieces in `blender/transport/_hallskit.py`) adds decor after
  every gameplay place is fixed, so halls.json's staff, seats, stands and counter never move: the attendant's things
  and coat, the KASSA sign, the cable and bus timetables, a lost property cubby (Aton keeps the game's own rack), tea
  in glass holders, a cake and glass globes over the buffet with one warm lamp more (550 lm), luggage by the seats, the
  porter's trolley, flower buckets, an umbrella bin, newspapers, a two-faced station clock, door mats, a painted frieze
  and four posters more. Nothing is solid. The wall samples live in `blender/transport/hall_walls.json` (written by every
  run with `HALL_VEST`; reconstructed from halls.json for the cloud, windows mostly unknown there), and without the
  models the previews show a plain shell built from them.
- **A station a traveller remembers (2026-12-22, round 5).** `Dresser.mural()`, `terrazzo()`, `sconces()` and `leap()`
  (pieces in `_hallskit.py`), decor only, so halls.json's staff, seats, stands, counter, keep and zones stay as they were;
  only the lamps change. The walls are painted in the hall's own colour between the dado's brass rail and the picture rail
  (`LEAP[style]["field"]`: Aton blue, Akademgorodok ochre, Zenit green...) with cast-stone pilasters every 1.7 m and an
  opal sconce on every other free one; the hall's centrepiece hangs on the solid wall nearest the core's exit: a big panel
  curved along the wall in strips under a brass frame and a gallery light (Aton: the town's plan, Zenit: the coast chart,
  the others a sea or sun mosaic) with the hall's one new real lamp (520 lm, warm) washing it. The ring's floor is terrazzo
  in bays (atlas `tile_7`) between brass strips, a brass line and stone dots along the dark band at the wall, black and
  white squares on the floor before the buffet (atlas `tile_2`), and a compass star in the floor where the lift and the
  stair come up (not at Aton: its ring is too narrow). The light has a mood: the four lamps round the stairwell 600 lm (were
  800) and warmer, the waiting seats 850, the attendant's pool 760, so the buffet, the desk and the mural are the bright
  islands. Material slots unchanged (only colours each hall already used). Previews: `HALL_AUTOCAMS=1` (off the lift both
  ways, in at the door, at the counter, the mural), `HALL_NIGHT=1` (dark sky, the hall's lamps), `HALL_CAMS`, `HALL_TAG`.

## Station life: the stations by the town's day (2026-11-21, backlog item 41)

The cable car carries the town: the same faces ride at the same hours, the halls have their own staff on a rota, and a
gale stops the line.

- `tools/station_life.py` -> `Content/Transport/station_life.json` (committed; rerun after the town or the network change).
  From `townsfolk.json` (homes, jobs, tempers), `town_places.json` and `network.json`:
  - **staff**: per hall an attendant (5:30..14:45, 14:30..24:00) and a barista (6:15..14:45, 14:30..23:45), two people a
    shift on a rota that covers every day (Mon-Fri / Sat-Wed), chosen among the townsfolk who work out of town, nearest
    their station first. Their duty in `townsfolk.json` becomes `work_station` (activities.json: hidden from the town while
    at work, holidays too) with `station`, `role`, `shift`; their sleep fits the shift; occupation
    `station_attendant|station_barista` (roles in `Localization/town/strings_<lang>.json`). `town_life.py` calls
    `station_life.apply()`, so a regenerated town keeps them.
  - **researchers**: the out-of-town workers with a studious temper work at the Akademgorodok (`work_away` + `commute:
    academ`, out 7:36..8:36, back 17:24..18:48 on weekdays).
  - **riders**: everyone's trips where the ride suits them better than walking (the way x 1.3, the terraces' stairs 10 s/m
    up, the ride at 6 m/s plus 2.5 min of lift and platform, 3.3 min to change at Zenith; a seeded liking for the ride, more
    for the old and the children; nobody rides for a way under 7 min): out-of-town workers via Aton, the researchers, the
    staff to the far halls, pupils to the school's stop, pensioners to the market on Saturday mornings, the beach on warm
    days (`if: warm`, 60 % of those days), the cinema's last show (12 % of evenings), a festival's end (`if:
    festival_end`, half of them). 301 riders, ~340 trips on a weekday (peak 8:00), ~125 on a warm Saturday.
- `Private/Transport/StationLife.{h,cpp}` (plain C++, the game and transportsim alike): each trip starts in the `from`
  hall (2..8 min there), then is a real trip of the network (`FNetwork::Travel`, rider ids from 200000), and ends with a
  minute or two walking out of the `to` hall; the rota (`OnShift`); the halls open 5:45..24:00, no trip starts after
  23:42, a trip the clock jumped past is missed. **The wind stop**: over 17 m/s (the weather's wind with its gusts) the line
  stops (`FNetwork::bWindHold`: nothing leaves a station or the depot, the cabins on the rope stop at the next station and
  stand open, calls wait), and goes again after 5 minutes under 12 m/s.
- Game: `ULyudTransportSubsystem` owns it (`GetLife()`, `LifeHour()`: the day turns at 4:00), starts the day's trips
  (a warm day: 20 C and dry at 13:00), feeds the wind, tells it a festival's end; the riders aboard cabins within 90 m get
  bodies (their town model, `ShownModel`, else their pool mesh; the town doesn't draw them meanwhile,
  `SetPresentedExternally`). `ALyudStationHall`: the attendant and the barista on shift now (their own faces; the next
  shift takes over out of sight; no attendant: the hall is shut, nobody in it), the riders waiting in or walking out of it
  in free places (seats, the counter while the buffet is open, standing by the railing, the windows, the diagram), a
  passer-by or two besides; the attendant turns to a regular (8 trips a week or more) for a word once a day
  (`line.transport.attendant.regular.*`); the waiting people talk now and then (`line.transport.wait.any|morning|evening|
  wind|stopped.*`). In the player's cabin: the next station (as before), the view on each hop 20 s out
  (`line.transport.view_<from>_<to>.1`), the wind stop and the going again (`wind_stop`, `wind_go`); text first, voices
  are item 36's.
- Tests: `tools/transportsim/run.sh town` (the rota every quarter hour of every day; a weekday, a warm festival Saturday and
  a gale morning on the real network: nobody left unfinished or in a hall at closing, no departure during the stop, waits
  under 15 min on a calm weekday), `python3 tools/station_life.py --check`, `tools/peoplesim/run.sh week`.
- Not yet: the attendant's rounds with a broom (no clip), riders walking the town's way to the station (the town still
  hides an out-of-town worker at its square; the station shows them from their home station), voices.
- Console: `Transport.Hall [station]` (the hall's people and the day's life in one line).

## Hall moods: who waits where, by the hour and the weather (2026-11-21)

The waiting people of a hall (the station life's riders and the passers-by) pick their places and what they do there by the
hall's mood (`FHallMood` in `Private/Transport/StationLife.h`, plain C++, tested by `tools/transportsim/run.sh town`):
the hour, a weekend, rain (PrecipRate over 0.1), the wind warning and the wind stop, whether the buffet's barista is on shift.
`HallPick` scores every free place out of the player's sight for the person (their age comes with `station_life.json`'s
riders; a passer-by is 18..78) and takes the best:

- the rush (7:00-9:30, 16:30-19:00): the counter, the railing, standing; the counter's line itself is the front door's
  (docs/front_door.md: `LineSlots`, `LyudFrontDoor::JoinSpot`), which riders join in the morning, in either rush and at a
  wind stop (`HallPick` never puts anyone in the line; its queue rule is the same "from the counter back" for the tests);
- the morning: the seats and the paper rack read (the old most of all); lunch (11:30-14:30) and the evening eat at the
  cafe's tables, more on a weekend;
- children (under 16) go to the windows and the diagram and look; teenagers to the windows too;
- rain: 2..4 more passers-by out of the weather (`HallFiller`), the windows and the counter fuller, words of the rain
  (`line.transport.wait.rain.N`); the wind stop: tea at the counter, words with the neighbour, the attendant talking to the hall;
- walking out of a cabin: never a seat or the queue, a look at the window or the diagram on the way.
- the reading and eating clips are seated ones (`ANpcBody::Drive`), so on a standing place (the paper rack, a standing
  table, the railing) and for the standing staff the hall shows a look or plain standing instead (`PoseAt`, `TickStaff`;
  the rule is `LyudTransport::HallPoseAtPlace` / `HallStaffPose` in StationLife.cpp, swept over every spot, hour, mood,
  age and roll by `tools/transportsim/run.sh town`).
  The same for the barista's work at the counter: `EPersonPose::Work` is the clerk typing, seated at a desk, so she is
  drawn standing while she works (`ALyudStationHall::Tick`).
  **Owed, the animations thread's**: standing clips for reading a paper, eating at a high table and working a counter.

The staff's routines (`TickStaff`, every 20..45 s): the barista works the counter while anyone waits at it (at once when a
queue forms), else wipes, looks about, reads in a late quiet hour; the attendant keeps the logbook in a quiet hour, looks up
at whoever comes off a cabin, speaks to the hall at a wind stop. T at the barista: she takes the order with a word
(`line.transport.barista.order.N`) and works the counter. A shut hall at night: E at the attendant's empty desk rings the
bell (station_chime), nobody comes, the station opens at 5:45 (`transport.hall.closed_note`).

## Cabin life: the people aboard (2026-11-21)

The station life's riders aboard a cabin near the player (`ULyudTransportSubsystem::DrawLifeRiders`) each have an act for the
ride (`CabinAct` in `Private/Transport/StationLife.cpp`, tested by `tools/transportsim/run.sh town`), by their age, how many
ride, the hour and the weather (fog: visibility under 1.5 km; rain over 0.1 mm/h):
- **at the glass** (standing at the side window, facing out): a child nearly always, fog or rain or not (their nose to it);
  the young often; grown-ups for the bay on a clear day, few in fog, in the dark or in a full cabin. At most two at the
  glass, one each side, the children first;
- **reading**: the old most, in the morning, on a grey ride;
- else sitting.
In the player's cabin someone says a word every 30-60 s (`line.transport.ride.<sea|any|fog|rain|night|kid>.N`; the child at
the glass says the "kid" ones) and a neighbour answers 3.5 s later (`line.transport.ride.reply.N`). Only the station life's
riders do this; the town's own people riding (RiderPose) sit as before. Children aboard: the pupils, and the children (7..13)
of a beach-goer's household going along on the parent's free days that are theirs too (`"group": "family"`, `"with"`: the
parent; the day's chance is the parent's draw and they wait the parent's minutes in the hall, so they ride together).

## Assets

- Windows: `optimize.py` reads each model's base colour under every face: dark, dull texels (and the lantern's amber) become a
  second material slot `TR_Glass*`, which the game replaces with real glass (M_TR_Glass); a copy of the shell turned inward,
  drawn a little in, without the windows, gives the room inside (`TR_Interior*`, plaster) with a floor in the crowns. Check the
  split with `TR_DEBUG=<dir>` (pictures with the glass red, the room blue).
- 3D: ten Hi3D v3.0 models from the Nano Banana renders (`design/transport/gen.json`, sidecars `gen/<step>.json`; made on fal,
  see the rule below), optimized by `blender/transport/optimize.py` (the cabin made a room by `cabin.py`, see above, line
  pylon split into feet / shaft / head so only the shaft stretches, corner pylon scaled whole, crowns 22k at 21 m; 1-2k
  textures) and packed by `pack.py` into `design/transport/game/transport_kit.glb` (local), sizes in `Content/Transport/kit.json`.
- `unreal/scripts/import_transport.sh`: the meshes and materials (`import_transport.py` -> /Game/Transport), the sounds
  (`IMPORT_ONLY=sfx/transport/ import_audio.py`), the voices (`IMPORT_ONLY=line.transport. import_voice.py`).
- Words: `localization/transport_strings.py` appends the 62 keys to the three tables (rerun after a strings merge).
- **Rule (Dima)**: images through the Higgsfield MCP, as one grid image cut into frames, gpt sunburst 2.5 medium 4K transparent
  for 3D references; 3D only through the hi3d MCP; voices and sounds through fal; every hi3d model optimized in Blender.

## Tests

- `tools/transportsim/run.sh test`: nothing runs unasked, Aton -> Akademgorodok and back, cabins go home, a change of lines,
  40 random trips (all arrive, never closer than 8 m).
- `tools/peoplesim/run.sh test` stays green with the ride hook.
- `unreal/scripts/test_transport.sh`: offscreen in Lvl_Scene01: the board, the diagram, the map tab, stations from the air,
  a ride Aton -> Akademgorodok; screenshots in Saved/TransportTest.

## Not done yet / ideas

A ticket or token at the kiosk, night lighting of the platforms, furniture in the crowns' rooms (they are reachable only by
eye now), the depot hall's inside, more lines as the town grows.
