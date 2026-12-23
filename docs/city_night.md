# Night state of the public rooms

When a café, a club, the library or the department store shuts, its rooms look shut: the chairs go up on the tables
(legs in the air, backs hanging over the edges), the bar stools go up on the counter, the library's chairs are pushed in
under the reading tables, and one lamp stays on over a counter. Before the doors open in the morning a cleaner mops
the floor (a bucket, a mop, damp streaks between the tables), and the department store has a night watchman who walks
its dark ground floor with a torch. Backlog item 29 (docs/interactives_backlog.md), built on item 25's dressing
(docs/city_dress.md).

## Files

| What | Where |
|---|---|
| Night pieces | `blender/city/night_kit.py`: `chairs_up_round`, `chairs_up_rect`, `chair_up`, `stool_up`, `chairs_stacked`, `mop_bucket`, `wet_floor`, `broom_dustpan`, `torch`, `night_lamp`, `lone_lamp`, `Gather` |
| Showroom of the pieces | `python3 blender/city/night_showroom.py -- [--samples N] [--res WxH] [--out DIR]` (a 10 x 6 m room: day and night sets side by side, the cleaner's corner) |
| The buildings | `blender/city/buildings/saucer_pavilion.py` (café «Тарелка»), `workers_club.py` (Rassvet), `cog_club.py` (the buffet), `capsule_library.py`, `department_store.py` (the café upstairs) |
| The "closed" lamp | `B.lamp(..., kind="closed")` (`blender/city/citykit.py`) -> `LAMP_KINDS` in `unreal/scripts/import_city.py` -> `ALyudCityBuilding::LampKinds` 2, switched by `ULyudWindowLights` |
| Previews at a game moment | `python3 blender/city/shoot_interior.py -- saucer_pavilion --cam 0,10,5.9,90,-14 --dress "hour=23,open=0" --night` |
| The cleaners and the watchman | `tools/town/town_night.py` (an add-on of the town generator, like `town_activities.py`), activities `mop_floor` (`mop_floor_late` for a cleaner's second building: one activity a duty) and `night_watch`, manners `mop` and `torch` |
| Their props | `blender/humans/props.py` `mop`, `torch`, `bucket` -> `/Game/Characters/Humans/Props/SM_Prop_*` (`unreal/scripts/import_props.py`) |

## How the swap works

A dress set only adds geometry (there is no "hide these pieces"), so the day's arrangement moves into a set of its own:

```python
day_g, night_g = nk.Gather(B), nk.Gather(B)
for t in tables:
    kit.table_round(B, ...)                          # the table stays: permanent, with its collision
    with day_g:
        chs = kit.around_table(B, ...)               # the chairs, cups, vases of the open hours
    with night_g:
        nk.chairs_up_round(B, x, y, top, n=3, ...)   # the same chairs up on the table
    B.spot(...)                                      # spots and things outside, as before (same ids)
day_g.dress("day_tables", open=True)
night_g.dress("night_tables", open=False)
```

`open` is the building's hours (`HOURS` in `import_city.py`; `ALyudCityBuilding` OpenHour..CloseHour). `nk.Gather` lets
the code that makes a chair and its seat's spot stay one loop; a plain `with B.dress(...)` block works where nothing
else is made in between. Whatever else sits on those tables (a newspaper, flowers on holidays) gets `open=True` too, or
it would stand inside the chairs at night.

A chair goes up by building it at the origin into a throwaway builder and turning it half a turn about its x axis
(a rotation, not a mirror: the faces keep their winding and their UVs), then onto the table top. On a round table each
chair sits 0.2 m out from the middle toward its side; two or three chairs a table fit, four don't (the seats would
overlap), so a small table takes two up and two pushed in.

The sets of item 29 in each building: `day_*` / `night_*` and `night_cleaner`. Seat things and spots keep their ids;
the hero can't sit on a chair that is up, but the rooms are locked while it is.

## The lamp left on

`nk.lone_lamp(B, x, y, z, yaw)` puts the green desk lamp on a counter and its light, kind `"closed"`: on from dusk to
dawn while the building is closed (`bNightLamp` in `ULyudWindowLights`); the room's public windows then glow at 0.12
instead of going dark, so a shut café on the promenade reads as shut, not abandoned. Outside any dress block (a set
holds no lamps). The library keeps the librarian's own desk lamp on the same way.

## The cleaner's morning

`night_cleaner` sets show `hours=(7, 10), open=False`: the bucket with the mop in it and the damp streaks
(`wet_floor`: thin crescents of `CT_Wet`, a glossy shade darker than any floor) between the tables from 7 until the
doors open. The library opens at 7, so its cleaner comes after closing (21..23). The year scan
(`tools/citydress/year_scan.py`) samples 7:30 for these.

The townsfolk (`tools/town/town_night.py`): two residents who had no work become cleaners (occupation `cleaner`), one
becomes the store's night watchman (occupation `guard`, role "сторож / night watchman / 夜警"):

| Who | Where, when |
|---|---|
| cleaner A | the café 7:00-7:50, the Rassvet's foyer 8:05-9:55, every day |
| cleaner B | the store's ground floor 7:00-8:50 (Mon-Sat), the library 21:05-22:25 every day |
| the watchman | the store 20:30-6:30 every night; sleeps 7:10-14:50 |

Each place is a walked round (`"round": 1`) of floor spots in its building, in by the street door (the café's way goes
up the spiral stair). An indoor round goes from spot to spot by the room's own ways (`FWorld::Wander` uses `Route`
within the place, not the street grid). At each spot the cleaner mops (manner `mop`: the mop swept side to side, the
bucket on the floor at their side, `ANpcBody::PlaceMannerProp`: every manner's prop rides on the main hand's socket,
placed relative to it each frame); the watchman holds the torch out ahead, its beam a
small spot light without shadows (`ANpcBody::PlaceTorchLight`, made the first time a body holds a torch).

The script keeps who has the jobs ("night_job" in townsfolk.json) and puts its places and activity rows before
`town_activities.py`'s, so either script can run last. `tools/town/town_life.py` runs it after the others.

## Checks

- `python3 blender/city/build_city.py -- saucer_pavilion,workers_club,cog_club,capsule_library,department_store --no-render`:
  every set 0 stretched UV, 0 degenerate faces; at most ~16 sets a building (the store has 16).
- `tools/citydress/run.sh`: the C++ and Python conditions agree; no set never shows.
- `python3 tools/town/town_night.py --check`, `python3 tools/peoplesim/check_town_data.py`, `tools/peoplesim/run.sh week`.

## On the Mac (owed)

- Import: `build_city.py` for the five buildings, `import_city.py` (the dress meshes, lamp kind 2), `props.py` +
  `import_props.py` (mop, torch, bucket), then a C++ build (LyudCityBuilding, PeopleManners, BodyGestures,
  PeopleLife, PeopleSim).
- Shots at 23:00 (chairs up, the one lamp, the windows faint) and 7:30 (the cleaner at the café), the watchman at night.
- A bench run against main (the dress meshes are a few thousand triangles a building, drawn only while shown; one torch
  light).

# The town after dark (look/r6-night-1222)

What a night view over the terraces showed before: every lit flat window one flat sheet of one of three colours at one
brightness (the warm and cool ones clipping to the same near-white), the shops dark from closing time, the lane lamps
glowing lenses over unlit asphalt, the squares' far lamps dots without a pool, the street-door lamps' opal bowls and the
neon letters glowing the same by noon as by midnight. No new light component anywhere; all of it is emissive material
and instance data set once (or on a change).

| What | Where |
|---|---|
| The lit panes as rooms | `M_City_WindowGlow` (`unreal/scripts/make_city_materials.py window_glow`, HLSL in `unreal/scripts/city_night_hlsl.py`), per-instance custom data from `ALyudCityWindows::Build/RebuildInstances` |
| The lamps' pools | `M_City_LampPool` (additive quad); `ALyudCityWindows` (lane lamps, lit with their lens), `ALyudPublicSpaces::FakePools` (promenade, park and square lamps past 80..140 m; nearer the pooled point lights do it). `lyud.CityWindows.Pools` (Effects Low 0) |
| Shut shops | `ALyudCityWindows::ScheduleLit`: after closing six in ten shops keep the window display lit (custom data level < 0: the tubes off, a spot or two on the goods) till 23:00..01:30, a quarter of those all night |
| Outdoor opal bowls, neon | `M_City_NightGlow` (make_city_materials `night_glow`), slots `NIGHT_GLOW_SLOTS` in `import_city.py`: outdoor opal (`CT_OpalOut`: street-door bowls, harbour lanterns) 0.6 by day, 4.8 at night (was 3 always; indoor fixtures stay `CT_Opal` at 3 all day); neon 1 by day, 9 at night (was 6 always); the sun's height from `SkyAtmosphereLightDirection`, nothing per frame |
| The Blender buildings' windows | `M_City_Window` (import_city `_window_master`): a `RoomTone` Custom node (city_night_hlsl `BUILDING_TONE`) turns one lit window in eight into a TV room (blue, cutting) and one in ten into a kitchen's strip light, by the window's warmth draw (the Lights texture's G); the rest keep the warm..cool lamp, the curtain and the height gradient |
| Fountains and the Cascade | `M_FountainStream` / `M_FountainDrops` (make_fountain_materials, city_night_hlsl `FOUNTAIN_GLOW` / `DROP_GLOW`): lit from below by lamps under the water, a warm white on the strands and the drops once the sun is down (`NightGlow` 1.6 / 1.2); the Sun fountain, the Academgorodok's, the Cascade's sheets |
| Offline check and pictures | `python3 tools/city_night/window_view.py check` (the HLSL compiled as C++ with -Werror; every kind has its windows), `gallery OUT.png` (every kind, six windows), `view OUT.png --eye lane --hour 21 [--before]` (a W3 lane at a game hour with the schedule ported) |

The rooms (kind = custom data 0; the draws are the window id's hash, `window_view.window_look` keeps the same):

| Kind | Share of the 1560 wall-flat windows | Look |
|---|---|---|
| 0 curtains | 519 | drapes to the sides in one of four cloths (red, ochre, olive, rose) glowing with the lamp through them, tulle in the gap; one in five drawn shut |
| 1 open room | 365 | tulle, the ceiling lamp's shade hanging in view, its patch on the back wall, a wardrobe's dark side in half of them |
| 2 kitchen | 218 (lower windows only) | the cool strip light under dark wall cupboards, a tiled wall, a warmer lamp in three in ten |
| 3 TV | 221 | a dark room lit blue by the screen, cutting every ~0.6 s (the material's Time: GPU only), a table lamp's warmth low down |
| 6 blinds | 237 | venetian slats let down to a height of their own, the room under them |
| 4 shop | the 32 promenade units | tube lights along the top, shelves of coloured goods, a counter, the shop front's posts; shut: the display only |
| 5 lens | the 153 lane lamps | a hot middle in a frosted rim |

Every flat window keeps the Soviet frame (two leaves, a transom with the fortochka over one, a sill), half have a pot
plant on the sill against the light; the lamp's strength runs 0.55..1.25 and one window in ten shows only the hall light
through an open door (0.3). Distant panes fade the fine patterns (tulle, folds, slats, tiles) to their mean by the
pixel's size on the pane (ddx/ddy), so a far facade does not shimmer.

Which windows burn: the schedule is the same, but each window now draws its room-by-room chance again once an hour at a
minute of its own (`Frac(WinHash, 17)` of an hour) instead of all on the hour: on the walls' 1560 windows on a December
evening main flipped up to 599 at once at 19:00, 20:00, ...; now ~11 a minute, at most 24 (`window_view.py` port). The room's up comes from the pane's centre height (custom data 5) and the world position,
so it holds whichever way the engine plane's UVs run. Which windows burn when is unchanged (the schedule and the town's
life); the twilight boost still scales each tint's Intensity.

Perf: the panes stay five instanced meshes (the kitchens moved into the cool one); custom data 6 floats an instance
(~37 KB over all), written once at the start and one float when a shop opens or shuts; the pane shader is a few dozen
ALU over windows a few pixels each. The pools: one instanced mesh of 153 quads (lit with their lamp, culled at 400 m)
and one of the squares' 143, both additive, no depth write, hidden by day and at Low. No tick added, no light added.

## On the Mac (owed)

1. `UnrealEditor-Cmd <uproject> -run=pythonscript -script=unreal/scripts/make_city_materials.py -unattended`
   (M_City_WindowGlow, M_City_LampPool, M_City_NightGlow; the others are rebuilt in place), and
   `make_fountain_materials.py` the same way (the stream and the drops glow at night).
2. `import_city.py` materials step (M_City_Window gets its RoomTone; MI_CT_OpalOut (new) and MI_CT_Neon go under
   M_City_NightGlow; MI_CT_Opal stays flat at 3; the street-door and harbour buildings must be rebuilt in Blender for the new slot).
3. C++ build (LyudCityWindows, LyudPublicSpaces).
4. Look: `lyud.Birds.Time 21 30` then `Dev.TpMap -556 425 90` (the W3 lane under the flats, looking along it), the
   promenade (`Dev.Tp promenade.evening`) at `lyud.Birds.Time 23` (shut shops' displays, the far lamps' pools), the
   town from the cable car or the cliff at 20:00 (pools on the lanes and squares), a street door at noon (no opal glow
   by day). `lyud.CityWindows.All 1` lights every window; `lyud.CityWindows.Pools 0` takes the pools off.

## The homes' lamps by the hour

A home has no staff: a plot building's lamps of kind `"public"` burn in the default hours 8..21 (`HOURS` in
`import_city.py`), the open wall flats' 6..24; `"lobby"` / `"stair"` (kind 1) burn from dusk to dawn whatever the
hour, `"closed"` only at night outside the hours. None casts a shadow, so a lamp's radius also reaches through walls
and floors. Round 9 (the open flats) uses this as the owner's habit: the rooms keep the house's hours, and only a
night person's one lamp is kind `"lobby"` (Lev Markovich's easel light, Gunnar's and Ilmar's radio desks, Soren
Mansour's desk lamp, the navigator Holm's bedside, Rohan Vinogradov's kitchen before the boats, the fisherman's bulb
and the keeper's landing in the wall flats); stair, hall and street-pole lamps next to an open home have a shorter
radius so they do not light it all night. Previews in the three moods (morning 8:30 low sun, evening 20:00, night 3:00):
`python3 blender/city/shoot_moods_homes.py -- wall_flat:keeper --mood night --hours 6,24 --cam 2.7,0.8,1.65,245,-10`.

Round 10 (`tools/city/lamp_data.py`, run by `import_city.py` at import; `python3 tools/city/lamp_data.py --check`):

- **The people's hours.** A home's room lamp (kind `"public"` in a building type without staff hours) that lights a flat
  somebody lives in burns from the first of its household to get up to the last to go to bed (townsfolk.json `wake` /
  `bed`, one arc of the clock: Colette Bauer's flat P-SERPENTINE/1-17 9:46..1:02, the Pembertons' larks 4:47..21:25), as
  `ALyudCityBuilding::LampFrom` / `LampTo` instead of the house's 8..21. The export gives no lamp its flat: the lamp goes
  to the flat whose window is nearest on its storey (within 4 m, the next flat's 0.5 m farther, no public room's window
  nearer); halls, shops and flats nobody lives in keep the building's hours. A lived-in open wall flat takes its
  household's arc as its hours (6..24 only when empty). 33 lamps in 11 plot homes and 10 wall flats today.
  A workroom (`WORKROOMS`: a flat nobody sleeps in that somebody works in) keeps its worker's hours there: Valentina
  Tadesse's studio P-T1H3/0-01 (lamps 2, 3, 5) 17:00..23:00, she paints in the evening and climbs up to the living drum
  1-02 to bed; dark at night. The Bergstroms moved out of it to 1-01 (`town_life.py` HOME_MOVES), which has no room lamp
  of its own in the export (its windows light by who is in, PeopleLife IsFlatLit).
- **Opal glass.** A building's opal fixtures glow only while their lamps burn: per opal material slot of its Detail mesh
  (`OpalSlots` / `OpalKinds`) the building makes one material of its own and sets its `Emissive` (3.0 or 0) when that
  changes (the 1 s pass, or at once at a light switch); never per frame. `B.lamp` puts a fixture's glass by its kind:
  `CT_OpalOpen` (kind public: the open hours, or a home's own hours), `CT_OpalClosed` (the shut room's night lamp),
  `CT_Opal` (stairs and halls, the kits' shades and lanterns: glows while any lamp of the building but the street poles
  burns). Exports made before round 10 have every fixture in `CT_Opal`: such a building's glass is dark only when all its
  lamps are off (by day for stair-only blocks, at night in a home whose people sleep) until it is built again.
- **Street poles.** The poles' lamps (`_surrounds` and ribbon_corner_block's posts, 1100 lm, radius 10) have an `aim`
  (out of the wall, ~54 degrees down; for older exports guessed from the door they stand by, else the front) and get a
  **spot light** of the shared lamp pool instead of a point light (inner 65, outer 70 degrees, no shadow, in candelas
  = lm / 4 pi so the pavement is as bright as before): nothing above and behind the head, so the rooms behind the wall
  stay dark. Lighting channels would not do it: a building's shell is one mesh, its rooms' walls and floors the same
  primitive as its facade, so a channel that kept the poles out of the rooms would keep them off the facade and the
  apron too, and Lumen's indirect light ignores channels. Round 9's shorter radii (cube houses) stay. Review fix
  (2026-12-23): at first the aim was ~37 degrees down with an inner cone of 55, which left the door under each pole in
  the cone's dark rim; now the back edge meets the wall ~2.3 m up, over the door's head, and the door is in the full
  cone (as bright as under the old point light, the same distance); the floors above stay dark, and past the wall only
  the hall's floor just inside the door catches a little (the edge drops ~1.5 m a metre).
