# Look round 8 (2026-12-22): the North and the Topi river edge — one Mac session

Branch `look/combined8-1222` (on `look/combined6-1222`). Nothing here was seen in Unreal or compiled; cloud checks only.

## Ordered steps
1. Build the editor (C++: `Private/Topi/*` river channel + ribbon, `Private/Plants/ProceduralGrass.cpp` herb drifts and
   trail bands (new `AProceduralGrass` properties BandSpine/BandOwned/BandBlend), `TerrainGen` drift input).
2. `make_topi_materials.py` headless, after make_sea_materials.py as in its docstring (river shallows by scene depth,
   straw line on the sand, M_TopiSand takes the landscape sand's colour at the dune foot).
3. `unreal/scripts/build_scene01.sh` (runs `import_terrain.py`: the hot spring pad, the east forest floor; then
   `import_world.py`: rewrites `forest_cover.fcv` (~40 s), lays the forests, herb patches and grass; its log
   should say "grass: 164 patches (14 bands)"). The terrain input now carries the dune-foot drift (blown sand laid
   on the existing Sand layer; no new layer).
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

10. `Dev.Tp topi_edge` by day: look east from (-1170, 905), walk north and south along X -1230: a wavering sand
    apron thinning into the grass, one sand colour across the seam.
11. Late summer by day: `Dev.Tp north_gate`, `north_hut`, `north_meadows`, `north_camp`, `north_spring`,
    `Dev.TpMap -300 1720`, `Dev.TpMap -150 1890`: grass along the whole trail, no squares, the trodden track bare.
    Compare `stat unit` at the camp on Low and Epic vs the batch before (bigger band patches lean on distance culling).

## What to watch for
- The far cut bank under the three bank lights may read as a grey wall: lower the cut-bank height in `TopiModel.cpp`.
- On phones the river's shallows need scene depth in translucency; without it the water now reads deep (shows whole).
- At Y 2020-2080 the North river's protected plain still meets the Topi sand directly (~60 m of edge).
- From above the trail's grass reads as a green ribbon; at eye level it should read as meadow (not seen yet).
- Not fixed: alder/dwarf-pine species boundary on 130 x 120 m cells (density is continuous); trees half-buried in the first ~60 m of sand.
