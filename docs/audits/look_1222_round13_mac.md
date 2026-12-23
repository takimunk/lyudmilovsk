# Look round 13 (2026-12-23, batch 11): Mac steps

On top of round 12 (look/combined12-1222, PR #301). Nothing compiled. Rated at eye height for summer day / evening / winter.

## What is in it
1. **Akademgorodok at night** (blender/academgorodok/plan.py square_lamps; AcademToggle.cpp; import_academgorodok.py):
   the ensemble had no street lamp within 154 m and the porch globes were dark glass. Ten 3.8 m 1950s park lamps (in the
   Square mesh, slots AC_Iron/AC_LampGlobe) and one shared MID per world on every AC_LampGlobe slot, Emissive set only on
   day/night change (cvar lyud.Academ.GlobeGlow, default 9). No lights, actors or textures. Evening 2-4 -> 5-6.
2. **North river head under Topi's dune** (tools/north_river.py foot_sand, tools/terrain.py, TerrainGen.cpp one term,
   topi_edge.tbl + topi_foot.txt rerun): sand fans down from the dune instead of a ruled seam; water starts in tongues;
   half() jump at the source fixed. Seam rows 73/111 -> 6/111. World compare: changes only inside X -1300..-1126,
   Y 1890..2250. **River winter**: M_North_River grows shelf ice from shallow edges when MPC_LyudWinter Ice.z is on.
3. **Sanatorium «Корона» grounds** (tools/public_spaces.py sanatorium_grounds, tools/sanatorium_grounds_patch.py,
   blender/city/buildings/round_sanatorium.py, check_plan GROUNDS exemption): 70 m of bare lawn now has a maple allée,
   gravel edge walk with sea-facing benches, slab forecourt, park lamps, birches by the procedures wing, procedural trees
   in the courtyard (the old box trees in the mesh are gone). Patched only the T5 box in public_spaces.json /
   town_plan.json / town_places.json (rerun the patch script after any merge). Draws flat (existing cells/sets).

## Steps
1. `git pull`, build the editor (AcademToggle.cpp, TerrainGen.cpp).
2. `python3 tools/topi.py --check` -> "up to date"; `python3 tools/sanatorium_grounds_patch.py --check` -> up to date.
3. Blender: `-b -P blender/academgorodok/build_academgorodok.py -- --no-render --lint --parts=Square`, then
   `STEPS=parts unreal/scripts/import_academgorodok.sh`.
4. `python3 blender/city/build_city.py -- round_sanatorium`, then `unreal/scripts/import_city.py` for round_sanatorium.
5. `UnrealEditor-Cmd <uproject> -run=pythonscript -script="unreal/scripts/import_north.py materials"` (needs the winter MPC);
   M_North_River must compile clean.
6. `import_world.py`, then `build_scene01.sh` with forests on (terrain rebuilds).

## Where to look
- Academ at ~22:00: `Dev.TpMap -259.1 533.7`, `Dev.TpMap -253.5 541.5`; `Transport.Ride aton academ` at night. Tune GlobeGlow 6..14.
- River head: `Dev.TpMap -1150 2046 180`, `Dev.TpMap -1200 2030` (14:00 and sunset). Winter: `Dev.Tp north_river`,
  `lyud.Winter.Ice 1`, `lyud.Winter.Snow 30` (cm; under 5 cm the ice shows clear, not white); also `Dev.Tp north_mouth`.
- Sanatorium: `Dev.Tp city.p_sanatorium`, walk the allée to the edge walk and the heads of ST-W5-09/10; noon, 21:00, December.

## Perf
No new lights, actors, ticks or textures. Academ Square +6,640 tris (Nanite). River material +~30 instructions on the same
translucent pixels (ice exits early out of winter). Sanatorium: 9 lamp heads in the fixed pool (24-64), shell -348 tris,
benches +1,056 tris; merged gravel/slab cells now span ~600 m (bounds larger, no shadows).

## Risks
- Academ MID on Nanite meshes not compiled; check every porch globe glows. Middle-path lamps 6 cm from the hedge.
- River ice width uses a view-angle depth estimate; ice only while the sea ice is shown.
- Sanatorium tree crowns are guesses (courtyard R 7 vs ring body R 12; wing birches vs balcony tips R 22): eyeball them.
  9 new lamp heads compete for pool lights at night.
- Winter views of the Akademgorodok yards and fountain ring (5) were not lifted.
