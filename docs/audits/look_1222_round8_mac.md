# Look round 8 (2026-12-22): the North and the Topi river edge — one Mac session

Branch `look/combined8-1222` (on `look/combined6-1222`). Nothing here was seen in Unreal or compiled; cloud checks only.

## Ordered steps
1. Build the editor (C++: `Private/Topi/*` river channel + ribbon, `Private/Plants/ProceduralGrass.cpp` herb drifts).
2. `make_topi_materials.py` headless, as in its docstring (river shallows by scene depth, straw line on the sand).
3. `unreal/scripts/build_scene01.sh` (runs `import_terrain.py`: the hot spring pad, the east forest floor; then
   `import_world.py`: rewrites `forest_cover.fcv` (~40 s), lays the forests and herb patches).
4. `python3 tools/people_map.py --north`, then `tools/peoplesim/run.sh test`.
5. `python3 tools/bird_habitats.py`; commit its json + LFS bin.
6. Optional: regenerate the in-game map (`ui_map*`, reads the cover).
7. Bench vs the batch before (Epic + Low): the North river spot, the Topi bank at 23:30, the town looking east.
   Expected: fewer trees (North woods 13.7k -> 12.0k, belt 125 -> 82 actors, east ~9 % fewer), river ribbon +3.5k tris static.

## Shots (by day ~13:00 unless said)
1. `Dev.TpMap -370 1772`, sit on the brow bench: the river visible over the valley (spruce vista cut).
2. `Dev.TpMap -340 1700` and walk north to `Dev.Tp north_river`: no tree on the trail.
3. `Dev.Tp north_river`, north bank: meadowsweet / fireweed as drifts, no squares.
4. `Dev.Tp north_camp`, `Dev.Tp north_meadows`: dwarf-pine thickets with meadow between, round camp clearing.
5. `Dev.Tp north_spring`, `lyud.North.SitSpring 1`: no pits round the pad, one way onto the deck.
6. From the ridge looking south-east toward map (-1000, 1400): no straight forest edge at Y 1450.
7. `Dev.Tp topi_path` and `topi_edge` (14:00): the dune front, the east woods behind with no ruled band.
8. `Dev.Tp ural_bank` at 23:30, at the towels: sandbar shallows thinning to a pale film, lapping line, straw line,
   the cut bank opposite. Walk 300 m each way along the bank: bends, width changes.
9. Same place by day with `lyud.Topi.Night 0`: the channel and the straw line.

## What to watch for
- The far cut bank under the three bank lights may read as a grey wall: lower the cut-bank height in `TopiModel.cpp`.
- On phones the river's shallows need scene depth in translucency; without it the water now reads deep (shows whole).
- Not fixed: the landscape-to-sand colour seam at the dune foot; grass coverage on the North trail in 60 m squares;
  alder/dwarf-pine species boundary on 130 x 120 m cells (density is continuous); trees half-buried in the first ~60 m of sand.
