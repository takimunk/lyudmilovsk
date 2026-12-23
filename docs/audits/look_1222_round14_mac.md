# Look round 14 (2026-12-23, batch 11 follow-up): Mac steps

On top of round 13 (look/combined13-1222, PR #316). Evening and winter only; summer day unchanged. Nothing compiled.

## What is in it
1. **Akademgorodok winter** (blender/academgorodok/plan.py winter_walk, tools/animal_map.py, tools/academ_winter_paths.py):
   the walk grid's paved cells in the ensemble did not follow the asphalt, so only 8 % of its walks were shovelled.
   Now 98 % (forecourt band, axis path, fountain ring, Novikova 1 front with door spurs, drives, grocery); yard doors'
   paths end on the drives instead of running to the town. animal_world.bin: 4937 cells change, all inside the ensemble's
   rectangle; heights identical; animal_places.json identical; animalsim passes. Winter 3-5 -> 6-7.
2. **Town by night** (tools/public_spaces.py axis/axis_runs, tools/axis_lamps_patch.py): the main axis (Y 905) from Sun
   Square up to «zenit» had 110-140 m unlit per terrace. 40 lamp heads in pairs every ~30 m on T1..T4 plus a pair at the W1
   flight's top, in the existing lamp ISM and FakeLampPools. Lamps kept out of terrace wall blocks (check_plan).
3. **Town after snow** (tools/winter/winter_walks.py -> Content/City/winter_walks.json, LyudWinter.cpp): the winter's
   cleared paths came only from the old flat town's street grid, so the promenade, Sun Square, lanes, axis and park lay under
   even snow. 1,334 strips (promenade broad and arcade walks, square ring and cross showing the granite sun, axis, lane
   footways, park paths) are marked as path on open cells; ~30,600 m2 swept. Winter 4-5 -> 6-7.

## Steps
1. `git pull`, build editor and game (LyudWinter.cpp).
2. `python3 tools/animal_map.py` (regenerates Content/AnimalsData/animal_world.bin, LFS: commit it from the Mac).
   Optional: `python3 tools/animal_map.py --out /tmp/g && python3 tools/academ_winter_paths.py --grid /tmp/g --check`.
3. No Blender, material or import steps; both JSON files are read at play.
4. Checks: `tools/axis_lamps_patch.py --check`, `tools/sanatorium_grounds_patch.py --check`, `tools/winter/winter_walks.py --check`.

## Where to look
- December dusk 16:30: `Dev.TpAt 9200 91290` yaw 180 (top of W1), `Dev.TpAt -10000 91290`, `Dev.TpAt -40000 91290`.
- Winter (`lyud.Winter.Snow 0.15` or `lyud.Weather.Preset snow`, then `lyud.Winter.AutoClearHours`): promenade
  `Dev.TpAt 9500 57000`, Sun Square `Dev.TpAt 3200 91290`, lane `Dev.TpMap -300 1000`, park `Dev.TpMap -58 1228`;
  Akademgorodok `Dev.TpMap -259.1 533.7`, `-245.8 596.0`, `-251.8 614.5`, `-276.9 640.2`, `-205.5 656.4`.
  `lyud.Winter.SnowOnPaths 10` to watch shovelling.

## Perf
No new components, lights, materials, textures or ticks. +40 lamp instances and +40 fake pools; 155 -> 195 heads in the
4 Hz nearest-lamp scan. Winter: one 56 KB parse on the worker and ~900 more 12 m path patches (StepPaths/FindDirtyPatches
once a game minute): measure.

## Risks
- LyudWinter.cpp not compiled (FJsonValue::TryGetArray, FMath::Floor/CeilToInt32).
- Cleared edges are stepped by the 1-2 m grids; berms should soften them.
- Axis lamps' fake pool quads hide under fresh snow until the walk is swept.
- Swept widths are guesses (winter_walks.py). animal_map's obsolete town street grid itself is not fixed.
