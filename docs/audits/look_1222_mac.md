# Look pass 2026-12-22: one Mac session for branch look/combined-1222

Branch = origin/integrate-1222 + PRs #112 #113 #114 #115 #116 #117 #125 #126 #127 #128 #129, the two follow-ups
look/aton-station-1222d and look/north-river-1222d, the speed thread's #136-#139 and #150, and the perf fixes
look/combined-perf-1222 (fluff pool, melt bytes, flake streak cap, dusk hue off in a whiteout, cloud-light hysteresis,
contact foam vs wave height). Everything merged without conflicts. Nothing here was compiled or seen in the engine.
Already done on integrate-1222 (batch 2): train kit, Europa textures, spacecraft, Topi river, winter and fluff
materials. The steps below are only what is new on top, each import once, in this order.

## 1. Build (once)
1. C++ editor + game build (LyudSky, LyudRainFog/FogHue, LyudClouds, LyudFestivalTown, LyudWinter/SnowModel,
   LyudStationBuild, LyudNorth/LyudNorthRiver, ProceduralForest ScaleSpread, TerrainGen, plant bake cache).
   Everything below that touches forests or terrain needs this build first.

## 2. Blender and generators (no editor)
2. `Blender -b -P blender/city/build_city.py -- all --no-render` (#112 slot changes, #113 roof clutter)
3. `python3 blender/south/build_south.py props_alley park_lamp litter_urn flower_bed` (#125 alley props)
4. `Blender -b -P blender/academgorodok/build_academgorodok.py -- --no-render` (#126)
5. `python3 blender/transport/exteriors.py`, then `Blender -b -P blender/transport/pack.py` (Aton station exterior)
6. `python3 tools/north.py` (north.json is committed: only a check) and `terrain.write_inputs` for the new bar bytes

## 3. Materials (UnrealEditor-Cmd -run=pythonscript, headless)
7. `make_sea_materials.py` (#127), then `make_topi_materials.py` (must follow the sea's)
8. `make_city_materials.py` (#112 M_CityProp paving, M_City_Surface)
9. `make_winter_materials.py` (flake streak cap; it also reruns make_plant_materials.py and make_needle_material.py for #116)
10. `make_grass_material.py`, `make_forestfloor_materials.py` (#116)
11. `make_rainfog_materials.py` (#129, #150)
12. `import_sky.py` material part: M_LyudSky, M_LyudClouds (#128, #129)

## 4. Imports
13. `unreal/scripts/import_city.sh` (import, then place; its materials step re-parents to M_City_Surface)
14. `unreal/scripts/import_south.py`
15. `unreal/scripts/import_academgorodok.sh`, then place
16. `unreal/scripts/import_transport.sh`

## 5. Terrain and level (once)
17. Generate the terrain with LyudTerrain from the new inputs (North bars: without the bar bytes the bars stay brown).
18. `unreal/scripts/build_scene01.sh`: runs import_terrain.py (M_Ground with #114 shore + #115 cliff), import_world.py
    (#125 portal, terrace concrete materials, North forests with ScaleSpread), and the rest.
19. `STEPS="place" unreal/scripts/import_north.sh` (props moved, 3 delta branch ribbons)
20. `python3 tools/people_map.py --north`, `tools/peoplesim/run.sh test`, `python3 tools/bird_habitats.py` (commit
    bird_habitats.json + LFS bird_world.bin), the sea depth map + pools step (the delta changed the coast).

## 6. Tests and benches (alone, --exclusive)
21. `test_north`, `STATIONS=aton COLLIDE=1 unreal/scripts/test_stations.sh`, `test_rainfog.sh`, `test_spaceflight.sh` not needed.
22. `tools/bench_forest.sh` on Epic (was 71 ms) and the route bench on Low/Medium/High/Epic vs integrate-1222.
    Knobs if a level regresses: `lyud.Clouds.Scud 0` (High/Epic, rain only), `lyud.Rain.Sheen` (ini 1/1/0/1/1).

## 7. Shots (one session; dev teleports in docs/dev_mode.md)
| # | Place | When / weather | Checks |
|---|---|---|---|
| 1 | Aton club corridor, the hero's desk | night, clear | must be as dark as on main (PP_Darkness untouched; new exposure terms are day-only) |
| 2 | Club forecourt from the door, down the alley | noon clear; `lyud.FrontDoor dusk 1` | #125 wing walls meet the ground, canopy, round lamp globes; Aton station's new face and name board |
| 3 | `dev.tp.cliff_stair`, beach under the club | noon July, `lyud.TideOverride -4.5` then `0` | #114 damp flat, ripples, strandline; #115 cliff strata; #127 shallows colour |
| 4 | `Dev.Tp city.p_pier` | sunny, then `lyud.Weather.Preset rain` | #127 contact foam round piles (none in troughs), #129 puddles, scud over the sea |
| 5 | Promenade `Dev.Tp promenade.dances` | rain then `lyud.Weather.Wet 1` | mirror puddles, ground sheen |
| 6 | Aerial over terraces T1-T3 | noon clear, `lyud.Clouds.Preset cu` | #112 walls/paving, #113 roofs, #128 silver clouds, lighter day sky |
| 7 | Sun Square / W3 lane | June day, F7 fluff | lying fluff fills nearest-first, no hitch on the cable car (`lyud.Fluff.Report`) |
| 8 | Promenade looking west | sunset, `lyud.Sunset.Profile 1/2/4` | #117 haze takes the sunset's hue |
| 9 | W2-W5 lanes | December 16:30, `lyud.Weather.Preset blizzard` | blue whiteout at dusk (not warm), wall drifts, short streaks near the lens |
| 10 | Upland / bluff over the forest | days 270, 285, 300 (timelapse) | #116 trees turn one by one, no step at rebakes |
| 11 | Meadow | days 110, 222, 270 + rain | patchy grass, wet trees |
| 12 | Academgorodok gates + grocery | noon | #126 |
| 13 | North crossing (-149,1996) looking N; mouth (247,2121) W; high (120,2160) | late October day, `lyud.TideOverride -4.5` | braids, delta, ribbons on the ground, `DebugReport` "branches 3"; woods in masses from the polar brow |
| 14 | Spring | `lyud.Winter.MeltOut 0.3`, `0.6` | patches bare south slopes first |
