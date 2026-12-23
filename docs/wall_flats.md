# The open wall flats

The retaining walls W2..W5 hold 520 two-storey flats (docs/city_plan.md, `wall_dwellings`). Ten of them are open: the
hero walks in, the residents are seen at home, the things tell who lives there, and each home has one small errand.
This closes the last line of P2 in [city_backlog.md](city_backlog.md).

| Dwelling | Variant | Whose home | Errand (quest) | Bring |
|---|---|---|---|---|
| W2-D025 | `clocks` | the watchmaker Zhuravlev | `wf_clocks` «Без четверти четыре» | `brass_screws` |
| W2-D090 | `bosun` | the bosun Hrytsenko and his dog | `wf_bosun` | `rubber_ball` |
| W2-D100 | `doctor` | Doctor Szabó and his son | `wf_doctor` | `notebook` |
| W3-D016 | `toys` | the toymaker Alesya Amada | `wf_toys` | `buttons_card` |
| W3-D074 | `photo` | the promenade's photographer Owusu | `wf_photo` | `magazine_travel` |
| W3-D103 | `fisher` | the fisherman Bautista | `wf_fisher` | `lure_spoon` |
| W4-D034 | `writer` | the columnist Aino Virtanen | `wf_writer` | `daily_paper` |
| W4-D066 | `piano` | the music teacher Maarja Haile | `wf_piano` | `candy` |
| W5-D013 | `coder` | the Lefebvres | `wf_coder` | `magazine_science` |
| W5-D068 | `keeper` | the lighthouse keeper's family | `wf_keeper` | `bird_feed` |

Every errand has the same shape: look at the thing that lacks something, get it in the town (existing items only), bring
it to the resident (`bring <item>@<person>`, handed over in a talk).

## How it is made

It follows the promenade units (city_interiors.md): one building type with variants, placed along a wall.

* **Plan**: `tools/city_plan.py` `WALL_FLATS` gives ten dwellings a `variant` and a `front`; under each the landscape
  keeps a level pocket (`FLAT_RAMP_START`, `FLAT_POCKET_HALF`) and `tools/city_mesh.py` leaves the doorway open.
* **Blender**: `blender/city/buildings/wall_flat.py`, exports `blender/export/city/wall_flat__<variant>.json` (+ glb,
  built per machine). Hall, kitchen and living room below, a stair, bedroom and a nook above; things (`B.thing`), spots
  for the people at home, dress sets by hour, weather and season (city_dress.md).
* **Look** (round 6): `LOOK` in the module gives each owner a palette (wall finish per storey and room, floor, kitchen
  splashback, sofa, bedspread, throw, curtains, rug, the two lamps' fixture, colour and strength) and `LIFE` their traces
  (worn paths, stains, salt by the fisherman's door, the keeper's boot marks, a carpet on the watchmaker's bedroom wall,
  cables over the programmer's floor); `_wallflatkit.py` draws the finishes into `B.detail` with the materials each
  variant already had (no new material slot), things, spots and ways untouched.
* **Light by the hour** (round 9; round 10: from the household's waking hours, `tools/city/lamp_data.py unit_hours`, 6..24
  only in a flat nobody lives in): the home's lamps burn 6..24 (`place_units(..., hours=(6, 24))`) and cast no shadow,
  so they are low (320-750 lm), warm or cold by owner and short (radius 3-5 m: a pool, the low morning sun readable, no
  light through the floor). Two lamps burn dusk to dawn instead (`when="stair"` in `LOOK`): the fisherman's bulb (up at
  half past three) and the keeper's landing lantern (he leaves for the light at 23:30); both are off by day.
* **Content**: `tools/city/content/x_wall_flats.json` and `strings/x_wall_flats.json` (ru, en, ja), compiled by
  `tools/city/interiors.py`; developer-mode teleports into every flat come out of the same run.
* **People**: `tools/town/wall_flats.py` (a post-step of `town_life.py --addons`) turns the ten places of
  `town_places.json` from shells into walked places: slots at the home's beds, sofa, desk and kitchen chairs, with the
  way up the stair. Slot counts and order do not change.
* **Engine**: no new C++. `unreal/scripts/import_city.py` `place_units(..., key="wall_dwellings", unit_type="wall_flat")`
  places an `ALyudCityBuilding` per open flat like the promenade's units.

## Checks

`python3 tools/city/interiors.py --check`, `python3 tools/city/quest_audit.py` (knows `bring`), `reach_audit.py`,
`python3 tools/town/wall_flats.py --check`, `bash tools/citysim/run.sh`, the build lint of
`python3 blender/city/build_city.py -- wall_flat --no-render` (0 stretched UVs, 0 picture repeats).

## Owed on the Mac (never seen in the engine)

1. `python3 blender/city/build_city.py -- wall_flat --no-render` (the ten glb).
2. Terrain and world mesh rebuild (the pockets and the open doorways change both): `unreal/scripts/build_scene01.sh`.
3. `unreal/scripts/import_city.sh` with the `wall_flat__*` types; the importer places the ten homes.
4. Walk into each (F7, Teleport, the flats), check the stair, the residents at home in the evening, one errand end to end.
5. A bench of one flat against main (alone, frame and memory).
