# The forest floor

What lies between the trunks of the woods (`AProceduralForest`): the ground's own micro-relief, the litter of needles
and leaves in the ground's material, and the 3D things on it near the player: dwarf shrubs, ferns, mosses, seedlings,
fallen leaves, cones, sticks, branches, logs, stumps, roots, stones, moss cushions. Baltic coastal pine, spruce and
birch woods (Zelenogradsk, Svetlogorsk). Everything follows the trees about, the calendar and the weather.

## Pieces

| What | Where | How |
| --- | --- | --- |
| Micro-relief | `Private/Terrain/TerrainGen.cpp` `ForestFloorRelief` | inside the forest mask only: mossy hummocks 0.2-0.45 m, shallow hollows, a windthrow (root pit ~0.45 m deep + soil mound ~0.55 m) on ~30% of 20 m cells; off tracks, protected ground and the bluff. On the 1 m landscape grid; finer bumps come from the litter photos' normals |
| Forest-floor mask | `ULyudTerrainMask::GetForestFloor` | the forest layer minus tracks, rock, sand, steep ground (2 m cells, built with the ground) |
| Litter field | `AForestFloor::LitterFrom`, `/Game/ForestFloor/RT_Litter` | 128 x 128 cells of 1.5 m round the camera: needles (pines, spruces), leaves (this autumn's + what is left of last year's), their hue, their decay; from every tree within 16 m (species, age -> height, crown radius, distance) and the calendar (each species' `LeafDropStartDay`..`BareDay`) |
| Ground litter | `M_Ground` node `ForestLitter` (`unreal/scripts/forestfloor_ground.py`) | over the forest layer: a leaf-litter photo tinted by the field's hue (birch/aspen yellow, maple/rowan orange-red, oak/alder brown), darkened and flattened by decay, feather-moss carpets where few leaves lie, warmer needles under pines; drought pales it, rime frosts it, wet flattens it (the rain's wet decal darkens and glosses it) |
| Ground cover | `AForestFloor`, plant system species | herbs `Bilberry`, `Lingonberry`, `Heather`, `Bracken`, `BucklerFern`, `WoodSorrel` (`PlantSpeciesFloor.cpp`, `FPlantSpecies::Herb`, 3 seeds each, a cheap LOD 1); grass tufts `FeatherMoss`, `HaircapMoss`, `ReindeerLichen`, `WavyHairGrass` (`GrassSpecies.cpp`); seedlings of `ScotsPine`, `NorwaySpruce`, `SilverBirch`, `Rowan` (their forest bakes, `UTreeBakeCache`, ages 2.5 and 5) |
| Litter and debris | `AForestFloor`, `Private/Plants/ForestFloorMeshes.cpp` | fallen leaves of every deciduous species in the woods (`PlantMeshes::BuildSingleLeaf`, by the field), falling leaves under the crowns in leaf fall, pine and spruce cones under their trees, birch bark curls, sticks, fallen branches, logs, stumps, roots round old trunks (pine, spruce and birch bark from `PlantMeshes::BuildBarkTextures`), granite and gneiss stones and boulders, moss cushions |

Where it may lie at all (the site guard, `lyud.ForestFloor.Guard`, on by default): never in the town, the
Academgorodok, a yard, on a station forecourt, a path or the paved walk grid, nor by a building or a roof. A ground
vertex grows the floor only if all of these hold:

- the walk grid (`Content/AnimalsData/animal_world.bin`, 2 m cells, made by `tools/animal_map.py` from
  `tools/world_map.py`'s zones) calls it forest: the old and wet woods' tiles outside the town's circle and the
  Academgorodok's ground (or a steep cell within 6 m of them); beyond that grid (the upland, the hills round the
  valley) the wild forests' own tiles (`AProceduralForest` extents);
- it is 15 m clear of every paved and yard cell of that grid and of the footprint of every actor tagged `NoTree`,
  `NoGrass` or `Roof` that stands on the ground (houses, the square, stations, vestibules, pylons, the rail; pieces over
  300 m are left to the ground trace);
- at least 3 trees of the wild woods stand within 12 m (the Academgorodok's garden and the town's forests, tagged
  `Academ` or holding maples, apples, poplars, and the lone planted trees, don't count);
- the terrain mask's forest-floor channel and the ground trace (the landscape, not a slab) allow it, as before.

Logs, stumps, boulders, branches and roots also need 6 wild trees within 15 m. Falling leaves come only from wild
trees and land only on such ground; the ground's litter field fades to nothing from 15 m to 6 m off anything built.

Placement: 8 m world cells aligned to the landscape's vertices, each traced at its 81 vertices once (ground height and
whether it is bare forest ground: the landscape, not a path or a yard), filled from a hash of the cell (every visit and
machine grows the same floor). What grows where comes from the stand round the cell (shares of pine, spruce, birch,
other broadleaf, and the light in the gaps) and patches over metres: lingonberry and heather under pines, wood sorrel
and buckler fern under spruce in damp ground, bracken in light birch stands, bilberry under all conifers, lichen in dry
open pine wood, feather moss carpets under the canopy. Three bands are laid out to their reach (near 18 m, mid 42 m,
far 70 m) plus a 12 m margin; when the camera has moved 6 m the kinds are re-committed from the cells already laid.
A commit is incremental (`lyud.ForestFloor.Incremental`, on by default): only the pieces that came into or left the
kind's ring (cull + margin round the layout centre) change. A piece that went frees its instance, a piece that came
takes a free instance (`UpdateInstanceTransform` + custom data) or is added on the end, and any left over are filled
from the end and the end removed. A kind with no change sends nothing. Nothing makes the render state again
(`MarkRenderStateDirty`), so the shadow-casting kinds no longer drop the virtual shadow map's cache over their whole
bounds at every step. Each piece remembers its instance (`FCellItem::Slot`), each instance its piece
(`FKind::Slots`), and a cell that is dropped or a near band that is laid again frees its pieces' instances first. The
falling leaves are kept by a key per leaf (its tree and number). Up to 8 kinds are committed a frame while they stay
within ~3000 instances touched (2 a frame for the full commit). `0` gives the old full commit (`ClearInstances` + all
of it again + a new render state, a couple of kinds a frame). For the same camera position both show the same
instances at the same transforms, with the same cull distances, density and seeds; only the instances' order differs.
`tools/forestfloorsim/run.sh` checks this headless (below). Kinds are hierarchical instances (HISM), each culled at
its own distance with a fade.
Under a roof (`lyud.ForestFloor.IndoorHold`, metres, off by default) the far bands (mid and far: the shadow-casting
wood and stones, most of the traces) keep their own ring centre until the camera is that far from it (at most 10 m,
the 12 m margin less 2 m for the commits' lag), so walking the club's corridor relays and sends them about half as
often. Their kinds have the whole margin past their cull, so everything within a kind's cull of the camera is still
shown, under the roof and out of the door; the near band keeps its 6 m step everywhere (its wavy hair-grass reaches
6 m past the band). The roof is a trace up from the camera at 10 Hz with the sky's rule (not an outdoor mesh on
lighting channel 1, or tagged `Roof`): two roofs running to hold, the first open sky to let go. Not held, the two
centres are one and move together, exactly as before.

## Season and weather

- **Calendar** (`UGameCalendar`, `DevDay` on the actor): herbs rebuild their mesh when their state changes
  (`PlantHerbs::State`: bilberry turns wine-red and drops its leaves from day 260-312, bracken browns from 255, ferns
  from 295, lingonberry/heather bronze in winter, berries in their weeks); mosses stay green; the near band (leaves,
  cones) is laid again every 3 days of the calendar; the litter field follows the day.
- **Rain** (`ULyudRainFogSubsystem::ReadWeather().Wet`, `lyud.ForestFloor.Wet`): everything darker and glossier (wet stone
  the most), leaf litter matted flat; puddles on flat ground are the rain's own wet decal (`M_WetGround`).
- **Frost / glaze** (`FLyudWeatherState::Frost`, `Glaze`, `lyud.ForestFloor.Rime`): rime on upward faces of litter,
  moss, shrubs and wood.
- **Drought** (dry and warm, `lyud.ForestFloor.Dry`): litter, moss and leaves paler and rougher.
- **Wind** (`MPC_LyudWeather.Wind`): shrubs and ferns sway by their height (a third of the open wind under the canopy),
  moss and grass stir, fresh loose leaves skitter in gusts, falling leaves drift with it.
- **Snow** (`ULyudWinterSubsystem`): the landscape's snow lift and `ALyudSnowNear`'s prints cover the floor as they are;
  anything lower than the snow lies there is not drawn at all, what sticks out is whitened on top. Litter after the
  thaw is matted and dark (decay grows through the winter and spring).

Parameters (added to `/Game/Weather/MPC_LyudWeather`: a landscape material may read only two collections): `LitterRect` (x0, y0, 1/size, on), `FloorWeather` (wet, rime, drought, rain),
`FloorSnow` (snow 0..1, wind 0..1).

## Console

`lyud.ForestFloor 0` hides it all (and the ground's litter). `lyud.ForestFloor.Guard 0` drops the site guard, `-1` also ignores the terrain mask (the old placement on a ground built before its forest channel: any landscape among any trees); both lay out again, tests only. `lyud.ForestFloor.Density` (next layout),
`lyud.ForestFloor.Shadows 0` (no piece casts a shadow; the graphics levels set it, off at Low, docs/graphics.md),
`lyud.ForestFloor.Incremental 0` (the old full commit at every relayout, for an A/B), `lyud.ForestFloor.IndoorHold 10`
(the far bands' ring held under a roof, above), `lyud.ForestFloor.Debug 1` (also the
commits so far, instances touched per commit and per kind), `lyud.ForestFloor.Wet / Rime / Dry` force the weather (negative:
the weather's).

## Performance

Measured 2026-10-30 (`tools/bench_forest.sh nofloor floorhalf`, Epic, one process, 2 rounds) on a heavily loaded Mac
(4 other Unreal/compile processes, ~100 ms frames instead of the usual ~26): forest segment 122.5 ms with the floor,
130.2 ms without, 130.2 ms at half density; terrace 87.3 / 91.1 ms. The floor's cost is below that noise; measure
again on an idle machine. Around the upland forest spot it holds ~63k instances in autumn (feather moss 19k, birch
leaves 26k, bilberry 7.8k, sticks 2.7k, cones 3.3k ...), ~100 in deep snow; laying out a cell is a few ms of traces
spread over frames (`TracesPerTick`). Cheap by construction: no collision except logs, stumps and boulders (simple
boxes); shadows only from logs, stumps, boulders, branches, roots and moss cushions (static, cached by the virtual
shadow map; no WPO); moss and leaves culled at ~13-15 m, herbs at 26-42 m with a LOD 1 from ~10 m.

## Building and checking

- `unreal/scripts/make_forestfloor_materials.py` (commandlet) builds `/Game/ForestFloor`; `FLOOR_GROUND_ONLY=1` also puts
  the litter into the existing `M_Ground` without rebuilding the ground (`=2`: only that). `import_terrain.py` puts it
  in when the ground is rebuilt.
- `unreal/scripts/shoot_forestfloor.sh` (offscreen `-game`): autumn eye-height and close views, a leaf carpet, wet, rime,
  drought, the frame time with the floor on and off in one process; `FLOOR_MODE=winter` with forced snow and a walk.
  Shots in `Saved/forestfloor_shots/`. FLOORTEST lines list every kind's instances, triangles and its mesh lint.
- Mesh lint (`ForestFloorMeshes::Lint`, in `DescribeState`): degenerate triangles, UV stretch (UVs in metres), coplanar
  overlapping faces of different parts, NaNs; every debris kind must read 0.
- `tools/bench_forest.sh nofloor floorhalf floorfull`: one-process A/B (`floorfull`: the old full commit, `lyud.ForestFloor.Incremental 0`).
- `unreal/scripts/audit_forestfloor.sh` (offscreen `-game`, winter): the Academgorodok's square, yard and garden with
  the old placement (`lyud.ForestFloor.Guard -1`, `FLOOR_BEFORE=0` for the mask-only one) and the guarded one, a forest view, then `AForestFloor::AuditMap` lays
  out every cell of the map without showing it and counts pieces outside the woods or within 15 m of paving, a yard or a
  built footprint (must be 0), writing the 2 m occupancy to `Saved/ForestFloorAudit/*.ffa`; `tools/forestfloor_audit.py`
  checks those files against `world_map.py`'s zones (Academgorodok, town, streets, club path, forecourt, promenade,
  stations, pylons, houses, beach, outside the old/wet tiles) independently of the walk grid.
- Terrain relief without UE: build `TerrainGen.cpp` with a small clang++ driver (docs/terrain.md).
- Commits without UE: `tools/forestfloorsim/run.sh [metres]` copies the commit functions out of `ForestFloor.cpp`
  unchanged and builds them against a mock HISM (`mock.h`). It walks with the Tick's layout round it (58 kinds with the
  real bands, culls and densities, cells dropped behind, the near band laid again, snow coming and going). After every
  commit it checks that each kind shows exactly the full layout's instances and custom data, and it counts the
  instances touched per 6 m step. 2026-12-22, a 1.2 km walk: full commit 226k instances touched a step (58 kinds
  cleared and sent again, 14 shadow kinds with 597 instances re-sent); incremental 16k a step (the rings' edges; the
  shadow kinds 33 instances), no render state made again, 0 mismatches, with in-order and swap removal both.
  It also walks into a building and out (60 m of woods, 59 m inside at 1.5 m/s with a 5 s stand, 80 m out) and counts
  what a camera would see missing (pieces of a fresh layout within their kind's cull, not shown). 2026-12-23: inside,
  frames sending instances 81 -> 66 with `lyud.ForestFloor.IndoorHold 10` (shadow kinds' frames 26 -> 15; the far
  bands relaid 9 -> 5 times), none while standing; 0 pieces missing outdoors, 0 mismatches.

## Known gaps

- Seedlings are the forests' own tree bakes and queue behind them: right after the level opens they come in once the
  forest bakes are done (a few minutes).
- The ground's litter is drawn from the field only within 96 m of the camera (beyond, the plain forest photo).
- Puddles in the forest's hollows are the rain's generic wet decal, not the terrain's wetness.
- Leaves blown along the ground stir in place (vertex shader); they are not carried across the floor.
