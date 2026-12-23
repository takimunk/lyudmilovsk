# Moving parts audit: wardrobe leaves, cupboard doors, sashes, drawers (2026-12-22)

Branch `interact-1222-moving` from `interact-ui-combined-1222` (`6d2930a5`). Scope: the town homes' things that are
"opened" by E (wardrobes, kitchen cupboards, windows/vents/balcony doors, the capsule bed's drawer). Before this branch
they were static: the act ran, a page came up, the latch clicked, and nothing in the room moved. Nothing here was built in
an engine (none in the cloud box): see "Must be seen in the engine".

## Audit: what was met and what failed

| # | Thing | Where (at base) | Met | Failed at base | Now |
|---|---|---|---|---|---|
| 1 | **Wardrobe** (`what=wardrobe`, `open_wardrobe`) | `_homekit.wardrobe_thing` -> `interior_kit.wardrobe`: one closed box in the detail mesh, a solid collision core | every home visit (23 wardrobes in 16 building types) | leaves never open; behind them nothing (a solid steel core box), so even a cut leaf would show a grey block | two leaves (`wardrobe_leaf_l/_r`) swing 100 deg opposite ways round their outer hinges; inside a plywood shell, a shelf with a hat box and a folded blanket, a rail with coats on hangers; the core cut back to back and sides |
| 2 | **Kitchen cupboard** (`what=cupboard`, `open_cupboard`) | `_homekit.cupboard_thing` -> `interior_kit.kitchen_unit`: the run's front was one face | every home with a kitchen (27 in 22 types) | door never opens, no inside | one wall-cupboard door (`cupboard_door`) swings 100 deg; inside a shelf, jars with lids, a pan, plates; the run's core split round the opening |
| 3 | **Window, vent, balcony door** (`"window"` acts, `FModel::ToggleWindow`) | `_homekit.window_latch`: a handle on a single huge pane | several a visit | the open air and the latch sound changed, the window stayed visibly shut (docs said "no moving sash yet") | a double window: fixed frame stays in the detail, a sash of house size (`window_sash`: casement <= 0.65 x 1.6 m swings 78 deg, balcony door <= 0.8 m full height 88 deg, vent <= 0.7 x 0.55 m at the top tilts 16 deg) with the room's sky pane (CT_WindowIn) on both faces and a lever; 10 in 9 types |
| 4 | **Twin cylinders' hexagon windows** | `twin_cylinder_house.py`: hex ring, opal inner pane, a closed inner sheet | P-T1H3, P-T3H1 | as 3, and a rectangular sash would have been wrong on a hexagon; the closed sheet would show a wall behind an open pane | `hex_sash`: the hexagon's inner pane swings on its left point (78 deg) or tilts on its bottom edge (vent); the inner sheet gets a hex hole and a reveal; 4 |
| 5 | **Capsule bed drawer** | `capsule_tower._bed_drawer`: a front face | P-CAPSULE, P-T5H1 | does not slide | `drawer` slides 32 cm out with a blanket inside, a dark 4 mm gap round the front; 2 |
| 6 | **The hand** (`TouchThing` -> `UHeroReachComponent::TouchToward`) | `LyudCityThings.cpp` TouchThing | every use | reached for the thing's middle | goes to the part's grip (the leaf's handle, the sash's lever, the drawer's pull) |
| 7 | **Sound** | acts' own sounds | every use | fine for opening (creak, doors, latch), nothing for a leaf meeting its frame | a soft `sail_bump_wood` as a leaf, door or drawer shuts (0.28; drawer 0.2); windows keep ToggleWindow's latch/knock; no new audio |
| 8 | **Townsfolk** | NPCs use things by schedule, not acts | daily | n/a | left alone: they don't run acts, so nothing they do moves a part (as the brief asks: only if it is the same path) |
| 9 | **Motor ship cabins** (cabin wardrobes, portholes, lux windows) | own builders, not `_homekit` | cruise | still static | not covered (see weaknesses) |

## Fixes made (one commit each)

1. `897a1756` **City kit**: `_P` piece groups (`group(name)`), recorded collision cores, `blender/city/moving_parts.py`
   (wardrobe_doors, cupboard_door, sash, drawer, the hollows and re-cores), `citykit.Building.parts/part_meshes/cut_parts`,
   `build_city.py` exports every part type once as `blender/export/city/parts/<type>.glb` (`SM_CityPart_<type>`, pivot at
   the hinge/slide origin, type = kind + geometry hash, so equal parts share one mesh), `shoot_interior.py --open F`.
2. `30eeaa5c` **City buildings**: twin cylinders' hex sash with the sheet's hole and reveal; capsule bed drawer.
3. `4a50291c` **City data**: every building json rebuilt (`parts`, `part_types`), `tools/city/interiors.py` writes each
   thing's `parts` in world cm/UE yaw into `interiors.json` (66 things, 89 parts).
4. `c5c89b00` **City parts** (C++): `FModel` reads `parts` (bad ones skipped, max 6 a thing), `PartGrip`;
   `ULyudCityThings::GetParts / IsThingOpen / PartsVersion`, the hand to the grip; new `ULyudCityParts`
   (`Private/City/LyudCityParts.cpp`): a 0.1 s timer (plots near every 0.5 s: shown < 25 m, gone > 35 m), plain movable
   static mesh components only near the hero, out of Lumen/distance fields, interior draw distance, no navigation, leaves
   block the pawn only (sashes nothing, no shadow), async mesh load, ease in/out (0.5 s leaf, 0.55 s sash, 0.42 s drawer, a
   0.12 s wait opening so the hand is there first), ticks only while something moves, nothing saved. Console
   `lyud.City.Parts.Report`, `lyud.City.Parts.Open 1|0|-1`; dev action `interiors.parts_open`.
5. `628d0b24` **Citysim**: `tools/citysim/partchecks.h` (fixture parse with bad parts dropped, the real data: every part's
   thing can be open, pivots and grips near, wardrobe leaves opposite, a window's sash state through ToggleWindow/ShutWindows).
6. `79c3458f` **City strings**: `dev.action.interiors.parts_open` ru/en/ja.
7. `b952c8bd` **Import city**: `import_parts` -> `/Game/City/Parts/SM_CityPart_<type>` (no Nanite, complex-as-simple),
   run from every `import`.
8. `69bc5873` **Docs**: `docs/city_interiors.md` "Doors, drawers and sashes that move", `docs/city_buildings.md`.

Perf: no per-frame allocation (TArray Moving with no shrink, components made only on show), no MarkRenderStateDirty (only
SetRelativeLocationAndRotation of moving parts), the subsystem's tick is off when nothing moves, the poll is a 0.1 s
timer over shown plots only (at most a few dozen parts), meshes are a few hundred triangles each. Far from homes the cost
is one timer walking ~30 plot spheres every half second.

## Checks run here

- `build_city.py -- all --no-render` (bpy 5.3.1): exit 0; renders of origami, terrace, twin cylinders and capsule
  checked open and shut (posed parts) - textures absent in the cloud (LFS), shapes and cuts right.
- `tools/city/interiors.py --check`: ok. `tools/citysim/run.sh`: 772 passed, 0 failed (new "doors, drawers and sashes
  that move": 9 ok).
- `tools/city/reach_audit.py`: 4 errors, 63 warnings; the same 4 errors (sanatorium hydro_charcot, school kit_clock_6, wave_tower
  fabric_clock and wave_prize_shelf) come out of base `6d2930a5` built the same way: not from this branch. The types with
  parts are clean except wave_tower's old yaw/wall warnings (none on a thing with parts; the audit does not model parts).
- `check_unity_names.py` 0 duplicated / 0 shadowed; `check_console_names.py` 0 duplicated; `check_devdata.py` 0 problems;
  `check_localization.py` and `check_data.py`: only the missing item icon pictures (as at base).
- Every `tools/*/run.sh`: all pass except animalsim (2), funfairsim (1), mannersim (35), sailfleetsim (1), townchatsim (1),
  togethersim (1: four role clashes), barksim (animal_world.bin is an LFS pointer here); each fails the same at base
  `6d2930a5` (run side by side). circlesim and togethersim, which compile CityThingsModel.h, build clean with -Wshadow -Werror.

## What the Mac must run

1. Build every building type (the kitchen and wardrobe fronts changed in all homes, so the details of all kitchen types
   changed, not only those with parts):
   `Blender -b -P blender/city/build_city.py -- all --no-render`
   This writes `blender/export/city/<type>.glb` and `blender/export/city/parts/*.glb` (23 part meshes). The types with
   parts: capsule_cluster, capsule_tower, cobogo_house, cube_houses, origami_row, pilotis_curve_slab, ribbon_corner_block,
   serpentine_slab, stacked_boxes, terrace_riser_housing, twin_cylinder_house, unite_block, wall_flat, wave_tower. Building
   only those is the minimum; a detail with its holes cut must never be imported without the parts (a hole with no leaf),
   nor the parts with an old detail (a leaf doubled over a painted one).
2. `unreal/scripts/import_city.sh` (import then place; each import process also imports the parts, so `TYPES=...` alone
   is enough to bring them). `place` is not needed for the parts themselves (interiors.json holds their world places)
   but is part of the usual run.
3. Compile (new files `Public/City/LyudCityParts.h`, `Private/City/LyudCityParts.cpp`), then play.

## Must be seen in the engine

- P-RISER1 or origami_row home: E on the wardrobe - both leaves swing out from the middle in ~0.5 s, ease in and out, the
  hand reaches the leaf's handle as it starts; coats, shelf, hat box visible inside, no grey block; closing the page swings
  them shut with a soft knock.
- Kitchen cupboard: the same with the door, jars and pan inside.
- Inner window (origami, terrace, cube houses): E opens the casement (78 deg into the room) with the latch click; the sky
  pane moves with it; walking out of the plot leaves it shut next visit. P-T3H1: the hexagon opens to the sky, the vent tilts.
- Capsule (P-CAPSULE): the bed drawer slides out with its blanket.
- `lyud.City.Parts.Report`: parts loaded and shown, `0 not imported`; `lyud.City.Parts.Open 1` / `-1`; F7 action
  `interiors.parts_open`. `stat game`: no cost from ULyudCityParts with nothing moving.
- Check the yaw and mirror of each part kind once (a leaf must swing outward into the room, not into the wall; a slide
  must pull toward the hero). The conversion is `yaw = plot yaw - 90 - kit yaw`, swing/tilt negated for the glTF mirror,
  derived on paper, not seen in Unreal.
- Light: parts are movable and out of Lumen's cards; check they are not too dark inside a dim room and that the moving sky
  pane (CT_WindowIn, emissive) doesn't flicker GI.

## Risks and weak spots

- Imports out of step (detail with holes but no parts, or the reverse) look broken; the doc and the import tie them.
- The hero can step into an open wardrobe's cavity (shallow, 0.5 m) and a leaf swinging open can touch his capsule if he
  stands very close: the leaf is kinematic and is not meant to push him; the movement should resolve the overlap (to be seen).
- Leaves block the pawn: an NPC walking past an open wardrobe is briefly blocked (pages close quickly).
- Not covered: motor ship cabins (own builders), school / chart drawers, the club's lockers.
- NPCs do not move parts (by design).
