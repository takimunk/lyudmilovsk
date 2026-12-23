# Town buildings

The town of Lyudmilovsk (plan: [city_plan.md](city_plan.md)) is built of original buildings in the spirit of
20th-century experimental architecture: Brazilian modernism, constructivism, brutalism, Japanese metabolism, shell
structures. None is a copy of a real building; each module names what inspired it.

## How a building is made

* `blender/city/citykit.py`: the kit. A `Building` collects the shell (`B.m`: exact collision, Nanite), details
  (`B.detail`: no collision), window cards (`B.window`), flats (`B.flat`), street doors (`B.entrance`), places for the
  life simulation (`B.spot`) and real lamps in enterable rooms (`B.lamp`).
* `blender/city/citymats.py`: the material slots (`CT_*`), shared by the Blender preview and Unreal.
* `blender/city/buildings/<type>.py`: one module per type (`INFO`, `build(B)`, optional `VARIANTS` per plot).
  Helpers: `_surrounds.py` (aprons, benches, bike racks, lamp posts at doors), `_furn1.py`, `../furn_int2.py`,
  `../furn_int3.py` (furniture), `_sheet.py` (thin curved shells), `_cons_util.py`.
* `blender/city/build_city.py -- <types|all> [--no-render]`: builds `blender/export/city/<type>[__<plot>].glb` (not
  committed) and `.json` (committed: footprint, entrances, spots, flats, windows, lamps), day and night previews in
  `renders/city/`, and a lint (triangles, stretched UVs, degenerate faces, coplanar faces lifted apart). It runs with
  Blender 5.x or with pip's `bpy`.

Frame of a building: metres, x along the street front (to the right seen from the street), y inland, z up; origin =
the plot's `front` point in `city_plan.json`; Unreal yaw = plot yaw − 90.

## Windows and lights

Every window is one opaque card seen from outside (`M_City_Window`): dark glass by day, a lit room with a curtain at night. UV 1 of the
card points at one texel of a 64 × 64 texture per building (R light, G lamp warmth, B curtain). `ALyudCityBuilding`
holds the meshes and the window table (`WindowIds`, `WindowKinds`, `WindowFlats`, filled by the import);
`ULyudWindowLights` writes a texel only when a light changes and uploads changed buildings in batches (at most four
times a second), never once per call. Slot row r sits at Blender v = (r + 0.5) / 64; glTF flips v, so the C++ writes
it into texture row 63 - r (`TexelOf`).

* From inside: every window also has a room-side card 1.2 cm behind it, facing in (slot `CT_WindowIn`,
  `M_City_WindowIn`, `make_city_materials.window_in`): unlit, emissive only, a bright sky pane by day (paler toward the
  horizon a third of the way up, a hint of sea blue below) and dark blue at night, after the sun's height read in the
  material (`SkyAtmosphereLightDirection` 0 = ALyudSky's sun): nothing is set per frame or per building. It lets no
  light in (rooms are lit by `B.lamp`); the `Windows` component stays out of Lumen and the distance fields, so neither
  card's glow costs GI. Parameters: `DayIntensity` (80), `NightIntensity` (4), `Daylight` (-1 = the sun; 0..1 forces
  it), `SunLo`/`SunHi` (sin of the sun's altitude, -0.05..0.10), `Frame` (the dark frame line, 0.018 of the pane).
  `B.inside_windows` = `"all"` (default) | `"public"` (public, shop, stair) | `None` | a set of window ids, or
  `B.window(..., inside=False)` per window. Cost: 2 triangles a window (+11.5 k over all types).
* Flats: the town life (`UPeopleLifeSubsystem`, branch town-life) calls `SetDriven(true)` and then
  `SetFlatLit("<plot>/<flat>", bOn)` (by reflection). Only windows it has set are its own; every other flat keeps
  the seeded evening (lights on at dusk when the household is home, off between 21:30 and 01:30, some early risers).
  If the town life goes away (`lyud.People 0`, no subsystem) or calls `SetDriven(false)`, all flats return to it.
  The hour comes from `ALyudSky::ShownTime()`, so windows and sun agree.
* Stair windows: dusk to dawn. Public rooms: open hours (`HOURS` in `import_city.py`).
* Lamps (`B.lamp`, ~1900 in town): buildings own no light components. A shared pool of at most
  `lyud.City.LampBudget` (default 24; with public spaces' lyud.City.StreetLights 12 a shared 36 until GPU numbers) movable point lights without shadows is handed every 0.5 s to the lit lamps
  nearest the camera within 45 m (fading over the last 6 m). A held lamp keeps its light unless another is 4 m nearer,
  a newly lit one comes up over two updates; lights that keep their lamp are not touched. Public lamps
  burn in open hours (0..24 = always), lobby/stair ones dusk to dawn.

Console: `lyud.City 0|1`, `lyud.City.Lights 0|1|2` (auto / all on / all off), `lyud.City.LampBudget N`, `lyud.City.Report`
(windows lit per building, lamps in reach, pool lights on).

## Roof clutter (look/town-roofs-1222)

`blender/city/roofkit.py`, called by build_city.py after a type's `build(B)`: what a flythrough sees on the flat roofs.
Brick and concrete vent stacks with caps, aluminium mushroom vents, steel hatches on their kerbs and TV masts with
crossbars, on the open CT_Roof / CT_Gravel faces over 2.5 m (6 m2 and more), 0.8 m in from their edges, clear of the
life sim's spots, things, lamps, doors, skylights and of anything of the building standing over the spot up to 4 m
(pergolas, canopies, higher wings, dressing sets). Into B.detail (no collision), seeded by the type/variant and the
face, the budget shared over a building's roofs by area: at most 40 items (~4 k triangles) a building; 15 types get
some (~23 k triangles over all of them, Nanite detail). `ROOF_CLUTTER = False` in a module (or a variant's
VARIANTS entry) keeps its roofs bare. The lint prints `roof clutter: N items`.

## Street furniture at the doors (look/r4-cablecar-streets-1222)

`buildings/_surrounds.py` (14 types call `add_surrounds`) dressed every street door with boxes: a three-slab bench, a
grey box for a bin, green boxes for shrubs and hedges, a square pole with an orange lens glowing day and night. Now,
from `blender/city/streetkit.py` (pure Python lathes, bent tubes, lofts and lumpy blobs with metre UVs; every face is
turned away from its shape's axis, so the door frames' mirror cannot turn a part inside out):

* the yard bench: cast-iron side frames (curved front leg, rear leg running up into the back stay, seat rail, armrest
  on a post, cast feet), five rounded timber seat slats and three back slats on the stay's slope;
* the lamp: a tapered concrete pole on a dark plinth ring, or a steel pole on a cast base with two rings; a steel swan
  neck out over the street to a dished shade with an opal bowl (CT_Opal: warm white, as the B.lamp fixtures);
* a cast-concrete tulip urn for litter, four bent-tube bike hoops on a sleeper, concrete flower vases with a clipped
  shrub, clipped hedges (rounded section, gentle lumps, rounded ends) in the new flat slot `CT_Shrub` (#34502A);
* the doorstep: the apron edged with a dark concrete kerb, a cast-stone sill across the doorway (flush with the apron,
  so an outward leaf still clears it) and a steel foot grate set in the apron past the leaf's sweep;
* the house number plate: navy enamel (CT_ShipNavy) with a white rim and the number in white strokes (digits only, no
  words in a texture), a stable number per building and door.

Every door's own way in (its width + 0.35 m each side, 2.2 m out) is reserved before anything is placed, so a bench
or a vase no longer lands in front of the next door. Collision stays cheap: the shell (exact collision) gets only the
poles and coarse cores inside each vase (six-sided) and hedge (octagonal); what is seen is in `B.detail` (Nanite).
Shell +50..+400 triangles a type, detail +1..+21 k (twin_cylinder_house the most); 0 stretched UVs, 0 degenerate.

## Round things shaded round (look/r5-b-1222)

The kit's meshes are flat-shaded (every face owns its corners), which made fruit, cheese and sacks read as cut gems.
`geom.Mesh.face(mat, pts, uvs, nrm=[...])` now takes a normal per corner; `build_city.to_object` writes them as the
mesh's custom normals (glTF NORMAL, imported as is), every other corner keeps its face's normal. Same vertices, same
triangles: free at run time. `_sheet.thick_sheet(..., smooth=True)` does it for a curved sheet from its grid.
First user, **the shell market** (`buildings/shell_market.py`): `_ball` (an ellipsoid: fruit, vegetables, cuts of meat,
loaves, fish), `_lathe` / `_wheel` (cheese wheels with rounded rinds and a cut wedge, churns, milk bottles, sweet jars,
bait tubs, seed sacks with a rolled mouth), `_heap` (a crate packed with potatoes, tomatoes, cabbages in their loose
leaves, cucumbers or onions, heaped proud of the rim with a crown), raked fruit trays stacked in pyramids, fish lying
on their sides with a forked tail and an eye, striped awnings that sag and end in a scalloped valance. The hypar
umbrellas went from 8 x 8 flat to 5 x 5 smooth quads a quadrant (the edges of a hypar are straight, so the outline is
exact): shell 15 168 -> 7 056 triangles, detail 41 661 -> 49 456, total 56 829 -> 56 512 (no more than before).
Before/after: `/mnt/project-files/round4-1222/market/`.

## Unreal

```sh
Blender -b -P blender/city/build_city.py -- all --no-render
unreal/scripts/import_city.sh                 # import (/Game/City) then place on the plots of Lvl_Scene01
STEPS=materials unreal/scripts/import_city.sh # only the materials (M_City_Surface, MI_CT_*, the world's MI_CW_*)
```

Moving parts (wardrobe leaves, cupboard doors, sashes, drawers: docs/city_interiors.md "Doors, drawers and sashes that move") are written beside the buildings to `blender/export/city/parts/` and imported with them to `/Game/City/Parts`; a building rebuilt with its parts must be imported with them (its detail has the holes).

`unreal/scripts/shoot_city_buildings.py` (quits on a Python error) takes offscreen day and night shots of a plot from the street.

## Weathering (look/town-views-1222)

* **M_City_Surface** (`unreal/scripts/make_city_materials.py` `city_surface`, `SURFACE`): the master of every textured
  `CT_*` slot (it replaces M_Academ_Master for the town; same parameters, so instances and meshes keep their paths).
  On top of the texture and the old world-aligned streaks, all from the world position (nothing per frame, one Custom
  node, one extra texture sample): a tiling breaker (the texture a second time, turned, faded in over ~3 m world
  blotches); slow macro tones (~5 m, stretched down the walls like rain-washed bands, and ~20 m); a tone per building
  (hash of the actor's position: one block a shade warmer, the next cooler); a damp splash band with a ragged top at
  the foot of the walls (height over the actor = the plot's front point); on faces looking up, tar and fresh-concrete
  repair patches and rings where puddles dried, lichen dots only on slots that are never indoors (Weather.y > 0.7:
  CT_Roof, CT_Gravel); soffits a shade sooty; on CT_Tile a 15 cm grout grid with a tone per tile. Per slot:
  `Weather` = (base band, top weathering, tile grid m, tones), table `SURFACE_WEATHER`. CT_Tile and CT_Louvre now carry
  texture sets (citymats.py); CT_TileWhite and CT_Cobogo stay flat (sinks, baths, the ship's canvas use them).
* **The terrace concrete** of `tools/city_mesh.py` (walls, stairs, seawall, lanes: glTF `City_Concrete`,
  `City_ConcreteDark`, `City_Asphalt`) gets the same master (MI_CW_*, no base band, lichen on the tops):
  `world_surfaces()`, run by import_world.py after the world's import and by `STEPS=materials import_city.sh`.
* Far off, the blocks whose features fall under a pixel (1080p, 90 degrees: a pixel is depth / 960 wide) fade to their
  mean and are skipped (`SURFACE_FADE`): lichen dots (14 cm cells) and the tile grid from 250 m, the dried rings
  (1.4 m cells) from 1371 m, each gone at 1.25 x its start; nearer pixels are exactly as before. The breaker, macro
  tones, repairs and house tone stay over a pixel in any view of the town and are not faded. Proof:
  `python3 tools/city/surface_fade_equiv.py OLD_make_city_materials.py` (near bit for bit, far mean colour within
  0.02/255); `... means` re-samples the means.
* Offline look without the engine: `python3 tools/city/surface_preview.py OUT` (a numpy port of SURFACE and of
  M_CityProp's paving; keep the constants in step).

## The types

| Type | Name | Style | Flats | Windows | Lamps | Variants | In the spirit of |
|---|---|---|---|---|---|---|---|
| bus_stop_kiosk | Остановка-киоск | late-soviet expressionism | 0 | 2 | 1 | 1 | Soviet concrete bus stops of the 1960s-80s (folded-plate roofs, mosaic panels, wave walls) |
| capsule_cluster | Капсульный кластер | metabolism | 24 | 58 | 17 | 1 |  Japanese Metabolism of the 1960s-70s (Kurokawa, Kikutake): prefab capsules plugged onto concrete service cores linked by bridges, here as a low-rise horizontal cluster |
| capsule_library | Библиотека-капсулы | metabolism | 0 | 57 | 21 | 1 |  Japanese Metabolism of the 1960s-70s (Kurokawa, Kikutake): prefab capsules cantilevered from a concrete service core; here as reading pods round a tall core over a glass-walled library hall |
| capsule_tower | Капсульная башня | metabolism | 127 | 157 | 3 | 2 | Japanese Metabolism of the early 1970s: prefabricated steel capsules bolted to concrete cores |
| clinic | Поликлиника | modernism | 0 | 34 | 11 | 1 | 1960s European health centres: white ribbon-window blocks with glazed stair towers |
| cobogo_house | Дом с решёткой-кобого | brazilian modernism | 16 | 82 | 10 | 1 |  Recife and Rio modernist apartment houses: cobogo breeze-block street screens, butterfly roofs, pilotis over a garden, free curved stair; massing and details are our own |
| cog_club | Клуб «Шестерня» | constructivism | 0 | 98 | 20 | 1 |  Moscow workers' clubs of 1925-30 (Melnikov, Golosov): a glazed cylinder of foyer and stair with hall wings radiating at different heights, one cantilevered over the door, roof lettering, a red stair tower; massing and details are our own |
| commune_slab | Дом-коммуна | constructivism | 16 | 102 | 10 | 2 | Soviet transitional-type communal housing of 1928-30 (Ginzburg, Narkomfin; skip-stop corridors, pilotis, ribbon windows, communal block on a bridge) |
| cube_houses | Кубические дома | experimental / postmodern | 5 | 35 | 3 | 2 | Tilted cube houses of the Netherlands (1980s): cubes on hexagonal pillar cores over a pedestrian street; ours are edge-down prisms in an arc with colour and height variation |
| culture_block | Дом культуры и спорта | brazilian brutalism | 0 | 115 | 13 | 1 | Lina Bo Bardi's SESC Pompeia (Sao Paulo, 1977-86): cave-hole towers, flying bridges, brick workshop shed with saw-tooth roof; massing, positions and details are our own |
| department_store | Универмаг | Soviet modernism | 0 | 54 | 36 | 1 | Soviet Univermag buildings of the 1960s-70s (arcade + glazed ground floor, mosaic/grille upper floor, roof sign) |
| hyperboloid_tower | Гиперболоидная башня-маяк | constructivism | 0 | 8 | 5 | 1 | Russian hyperboloid lattice towers of the 1890s-1920s (straight steel bars between rings) - original proportions and use |
| lifeguard_tower | Спасательная вышка | resort modernism | 0 | 6 | 1 | 1 | concrete beach watch towers of the 1960s-70s Mediterranean and Baltic resorts |
| origami_row | Дом-оригами (ряд складчатых домов) | experimental folded-plate | 7 | 70 | 16 | 1 |  1960s-70s experimental folded-plate concrete housing: terrace houses whose roofs and street walls fold into one zigzag plate; original massing and proportions |
| pilotis_curve_slab | Изогнутый дом на V-опорах | brazilian modernism | 20 | 86 | 14 | 1 |  1950s Rio modernism: Reidy's curved housing blocks, Niemeyer's V pilotis, brise-soleil, cobogo stair tower, azulejo lobby panel; massing and details are our own |
| plain_block | Жилой дом (пятиэтажка) | modernism | 20 | 140 | 4 | 0 | late 1950s-70s European social housing slabs with loggias and brick stair towers |
| ribbon_corner_block | Дом с лентой (угловой конструктивистский дом) | constructivism | 48 | 181 | 17 | 1 |  Leningrad and Moscow constructivist housing of 1928-32: ribbon windows, glazed cylindrical stair drums, cantilevered balconies with tube railings, a shop on the ground floor, roof solarium |
| round_sanatorium | Санаторий «Корона» | soviet modernism | 120 | 493 | 9 | 1 | 1980s round resort buildings of the Crimean / Black Sea coast (ring sanatoria on stilts), Soviet late-modernist concrete with painted accents; the sawtooth crown of angled balcony bays and all proportions are our own |
| saucer_pavilion | Кафе «Летающая тарелка» | late-Soviet experimental modernism | 0 | 74 | 20 | 1 | 1970s Kyiv 'flying saucer' pavilion and Soviet space-age café architecture; here a lens-shaped saucer on splayed legs with a spiral glazed core |
| school | Школа | modernism | 0 | 177 | 13 | 1 | mid-century courtyard schools: Scharoun, Aalto, Soviet ribbon-window standard schools |
| serpentine_slab | Змеевидный дом на опорах | brazilian modernism | 210 | 831 | 3 | 1 | Brazilian modernism: Reidy's serpentine Pedregulho, Niemeyer's pilotis, Rio brise-soleil, cobogó screens, azulejo-tiled stair towers |
| shell_chapel_hall | Дом собраний «Своды» | brazilian modernism | 0 | 25 | 15 | 1 |  Niemeyer's 1940s Pampulha pavilions: parabolic concrete vaults, azulejo murals, a free-form canopy on slim columns; original massing, here a row of four vaults of different spans as a community hall |
| shell_market | Рынок под оболочками | mexican shell modernism | 0 | 0 | 16 | 1 | 1950s Mexican concrete umbrella shells (inverted hypar umbrellas on one column) - original layout and proportions |
| stacked_beam_tower | Дом-мост (балочная башня) | brutalism | 36 | 192 | 6 | 1 | 1970s Soviet / Georgian 'space city' ideas (Tbilisi linear and bridge houses), Kenzo Tange's Yamanashi cores, Moshe Safdie stacking; massing, proportions and details are our own |
| stacked_boxes | Дом-соты (штабель коробок) | brutalism / prefab megastructure | 104 | 508 | 3 | 1 | 1967 Montreal stacked-box housing (prefab concrete boxes heaped in a terraced pile with roof gardens); here: canyon stair-streets, retaining-wall backdrop, towers and bridges of our own |
| terrace_riser_housing | Террасный дом у лестницы | brutalism / metabolism | 24 | 62 | 3 | 2 | Japanese hillside concrete-terrace housing of the 1970s-80s (stepped gardens, public stairs between terraces) crossed with stacked-box ideas |
| twin_cylinder_house | Дом из двух цилиндров | constructivism | 4 | 174 | 0 | 2 | Konstantin Melnikov's 1920s cylinder-house experiments in Moscow (hexagonal window honeycomb), rationalist avant-garde of the 1920s |
| unite_block | Жилая единица (бруталистский дом на опорах) | brutalism | 196 | 935 | 4 | 1 | early-1950s Marseille housing unit (Le Corbusier): pilotis, loggias with coloured sides, shopping street at mid-height, roof terrace with sculpted forms; original proportions and bay system |
| wave_canopy | Волнистый навес ярмарки | brazilian modernism | 0 | 5 | 39 | 1 | 1950s Brazilian park marquees: a free-form concrete slab on slender columns over a promenade - original plan and section |
| wave_tower | Башня-Волна | brazilian modernism | 142 | 951 | 35 | 1 | 1950s-60s Sao Paulo / Rio residential towers with undulating brise-soleil, azulejo cores, shopping arcades under glazed bases (Niemeyer / Reidy / Artigas era); original design |
| workers_club | Рабочий клуб (кинотеатр) | constructivism | 0 | 34 | 27 | 1 | Soviet workers' clubs 1927-30 (Melnikov's clubs, Golosov's Zuev club: cantilevered auditorium volumes, signage bands, raw concrete and red) |

Flats and windows counted on the first variant of a type.
