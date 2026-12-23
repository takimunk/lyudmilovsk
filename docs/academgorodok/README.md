# Академгородок Лаборатории № 2 АН СССР

The ensemble of three houses of Laboratory No. 2 (Kurchatov's lab; Moscow, Shchukino, 1945–48; architect
L. B. Karlik under I. V. Zholtovsky) stands before the town, where the cable car brings you down: its square
opens towards the lower station, its two gates lead on into Lyudmilovsk. Every house can be entered: nine
stairs, sixty furnished flats and the ground-floor «Гастроном № 7».

## What is known and what is inferred

| | Source | Confidence |
|---|---|---|
| Footprints, the fan layout, gate gaps (14.3 / 15.4 m) | OpenStreetMap ways 27830839, 27830823, 27830844 | measured |
| Storeys (4 + 3 + 3), ceilings 3.4 m, 2 flats a landing, 60 flats | Wikipedia, press (`interior_notes.md`) | stated |
| Square facade of Novikova 1 (4 windows between three loggia bays, loggias on columns, gables with oculus and swags, dark rusticated portal, modillion eaves) | photos `commons_Marshal_Novikov_str._1_1_/_2_` | measured on photos |
| Side houses' street facade (portals with arched doors, balconies on consoles, pedimented windows, small gables, hooded ground-floor windows), the quoin and the "1947" cartouche | 1946 elevation `m24_2015_houses_06.jpg`, photos | drawing + photos |
| Korpus II is the mirror of korpus I | the 1945/46 setting-out drawing `m24_2015_houses_05.jpg` | stated on the drawing |
| Gates: scroll pylons and the arched wicket block | photos `..._gates`, `18563431703` | photos |
| The gate wings' smooth S edge, raised white moulding and spiral volutes (`plan._gate_wing`) | the owner's photos `academ_photo_arch1/2` | photos |
| Yard entrances: a concrete canopy on two iron brackets with an opal globe under it (`plan._yard_porch`, mesh only, no light) | none: typical of the period | inferred |
| Courtyard facades, end facades | single photos | partly inferred |
| Flat plans, stair cells | **inferred** (no plan is published): dog-leg stairs behind the entrances, a corridor across each flat, rooms between the window axes; sizes from listings | inferred |
| Gastronom hall | museum photos (`gastronom.py`) | photos, early-1950s fittings inferred |
| Grocery pavilion behind Novikova 1 (`grocery.py`: the Gastronom's hall in a one-storey ochre pavilion, hipped roof, enamel sign; eared architraves with keystones, sills, a hood on consoles over the hall door, corner lesenes, blind windows on the ends, after the owner's photo `academ_photo_shop`) | none: a game addition (the museum holds the old hall, which is the library in the game) | invented |
| Furniture | the museum's flat of B. V. Kurchatov (`furniture.py`) | photos |

The doors are wider than the period ones where needed: every doorway is at least 1.10 × 2.20 m (the game's
standard is 1.08 × 2.10 m, `tools/character_standard.py`).

## The arrival: the street and the station's forecourt

The street along the square (`plan.square_mesh`, ensemble x 80..89) has cast-stone kerbs on both sides (2.5 m stones,
dropped where the yard drives and the crossing meet the square's side), a zebra on the square's axis and a dashed
centre line. Across it, between the kerb and the lower station's podium, the station's **forecourt** (`plan.forecourt`,
`FORECOURT`): a 21.5 m wide bed (wider on the side the street door opens to) of 1.5 m precast slabs with dark joints, a cast-stone frame and a cast-stone band on the
axis leading from the station over the zebra to the fountain, eight octagonal concrete bollards along the kerb and two
benches (layout `benches`) facing the square. All in the Square part's own material slots (no new section).

## The square's lamps (the evening)

Ten park lamps of the 1950s (`plan.square_lamps`, `SQUARE_LAMPS`): a stepped cast-iron plinth, a tapering post, a collar
and a cup under one opal globe, 3.8 m. A pair either side of the crossing on each kerb (clear of the zebra), a pair at
the axis path's middle and four round the fountain's ring, flanking the paths. Mesh only, in the Square part's
`AC_Iron` and `AC_LampGlobe` (the porches' material, already in the level): no light. At night (the sun under 0.5 deg,
off again over 3 deg) every `AC_LampGlobe` slot of the ensemble glows, the yard porches' and the portals' globes too:
`AcademToggle.cpp` gives them one shared MID and sets its `Emissive` only on a change (`lyud.Academ.GlobeGlow`,
default 9; 0 keeps them dark). Before, the nearest street lamp stood 154 m away and the globes were dark glass.

## The winter: cleared walks

After a snowfall the janitors clear the walks the square is laid with, and the snow goes into banks beside them
(docs/winter.md "Paths and shovelling": the winter cuts its paths from the walk grid's paved cells). `plan.winter_walk`
says which: a 4.5 m strip along Novikova 1's square front with a short spur to each of its square doors, the axis path
from it past the fountain, over the zebra and along the forecourt's cast-stone band to the station, the ring round the
fountain's bed (the benches stand on it), both drives through the gates into the yard and the grocery's forecourt;
`tools/animal_map.py` marks exactly these paved inside the ensemble (the rest is yard). The yard doors' own paths
(a doorstep's path to the nearest cleared walk) now end on the drives, a few metres away. The lawns, the beds, the
street and the rest of the forecourt keep their snow; the hedges, the benches, the lamps' caps and the drained
fountain take the map's snow as before. Before, the grid marked the square's whole south half paved (wide paving
keeps its snow) and the apron, the ring's west half and the drives not: nothing on the square was cleared and the
doorsteps' paths ran across the yards to the nearest cleared street, out in the town.

`python3 tools/academ_winter_paths.py --grid DIR --png OUT.png --check` (DIR: `tools/animal_map.py --out DIR`) repeats
the winter's path mask offline and draws it over the ensemble: 98% of the walks cleared, 4% of the rest (the 2 m
grid's steps and the doorsteps' paths); 8% and 7% before.

## Files

* `blender/academgorodok/` — the build (pure-Python geometry + Blender for details and export):
  `plan.py` (plan, facades), `interiors.py` (floors, stairs, flats, walking routes), `details.py` (detail meshes),
  `gastronom.py`, `grocery.py` (the grocery pavilion round it), `furniture.py`, `materials.py` (Blender preview materials), `geom.py`, `common.py`,
  `build_academgorodok.py` (the build), `preview_*.py` (preview renders of the parts).
* `blender/export/academgorodok/layout.json` — where each part goes (ensemble frame), the square's trees, the lamps,
  the walking routes. The `.glb` it was built with is not committed (`build_academgorodok.py` makes it).
* `unreal/Lyudmilovsk/Content/Academgorodok/` — the imported meshes (Nanite, full-resolution fallback for complex
  collision), materials and textures.
* `tools/world_map.py` — `academ()`: the ensemble's place on the map; its ground is levelled and the town's houses
  keep out of its rectangle (`academ_flat`).
* `textures/academ/` — plaster, rustication, brick, roof steel, timber… (`tools/fal_academ_textures.py`).
* `docs/academgorodok/facade_notes.md`, `interior_notes.md` — the measurements and reasoning; `SOURCES.md` — every
  source and licence.

## Rebuild

```sh
/Applications/Blender.app/Contents/MacOS/Blender -b -P blender/academgorodok/build_academgorodok.py -- --no-render
unreal/scripts/import_academgorodok.sh          # import (Interchange), then place it in Lvl_Scene01
```

A full `unreal/scripts/build_scene01.sh` places it too (`import_world.py` calls `import_academgorodok.place`).
Without `--no-render` the build also renders views matched to the reference photos into `renders/academgorodok/`.

## Checks (offscreen, no window)

```sh
unreal/scripts/shoot_academgorodok.sh           # shots from the photos' viewpoints, 5..300 m, inside
unreal/scripts/test_academ_walk.sh              # the character walks every stair and into every room
LABEL=academ EXTRA="-LyudBenchPasses=on=lyud.Academ+1|off=lyud.Academ+0" tools/bench.sh 3
```

`lyud.Academ 0` hides the whole ensemble (and its collision) at run time, for A/B benchmarks.
`ACADEM_CMDS="lyud.SkyHourOffset -3.5"` before the shots moves the sky to midday.
