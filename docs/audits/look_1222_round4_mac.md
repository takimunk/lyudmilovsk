# Round 4 + walk fixes 2026-12-22: one Mac session for branch look/combined4-1222

Branch = look/combined-1222 (PR #152, already in the Mac's batch 4) + three round-4 branches + two fix PRs:
- look/r4-underwater-europa-1222: underwater look (depth dimming, view-dependent water colour, caustic web, sun shafts, weather)
- look/r4-topi-ship-1222: Topi marram tussocks (grass preset TopiMarram), patchy ripples soft at night, night fill on bank props
- look/r4-cablecar-streets-1222: street-door benches, lamps, urns, hoops, vases, hedges, doorsteps, house numbers; lane lamps and kerbs
- PR #197 fix/yard-bench-seats-1222: yard benches' seat boards, benches off doorways, check_bench_seats
- PR #202 fix/stairs-teleports-fire-1222: club stair out of the ground, bandstand step collision, teleports, fire light, check_stairs, check_fire_light
Merged without content conflicts (only the two new suite rows/doc items, kept both). Not compiled or seen in the engine.
If batch 4 already holds #152, start from step 1 here; if #197/#202 were taken on their own, skip their steps.

## 1. Build (once)
1. C++ editor + game build (LyudSea/LyudUnderwater, GrassSpecies/PlantMeshes, LyudTopi/LyudTopiProps, CityKit stage collision,
   HeroCharacter step limits, LyudCampfire/LyudFestival fire light, ALyudSky::GetExposureOpenEV).

## 2. Blender (no editor)
2. `Blender -b -P blender/city/build_city.py -- all --no-render` (streets on 14 types + yard benches on school, wave_tower,
   stacked_boxes, hyperboloid_tower; one run covers both).

## 3. Materials (UnrealEditor-Cmd -run=pythonscript, headless)
3. `make_sea_materials.py` (PP_LyudUnderwater), then `make_topi_materials.py` (M_TopiSand; must follow the sea's)
4. `make_grass_material.py` (dead marram blades straw)
5. `import_topi.py` with `TOPI_STEP=textures` (prop masters' NightFill emissive)

## 4. Imports
6. `STEPS=materials unreal/scripts/import_city.sh` (MI_CT_Shrub), then `unreal/scripts/import_city.sh` (import + place)

## 5. Terrain and level (once)
7. Full `unreal/scripts/build_scene01.sh`: new keep_flat corridor under the club stair (terrain), City_Lamps_* meshes with
   LAMP_DRAW_M 220 m, world_surfaces concrete on them. Do not regenerate public_spaces.json.
8. `python3 tools/check_stairs.py` (0 problems after the rebuild; "club stair buried" before it means the old terrain).

## 6. Bench (alone)
9. Underwater A/B: `lyud.Underwater.Shafts 0`, `lyud.Underwater.Caustics 0` at `lyud.Europa.GoHatch` by day; route bench on all
   levels vs batch 4. Topi marram is fewer instances (-53%). Streets +134k Nanite tris, +5.6k collision tris (memory slightly up).

## 7. Shots
| # | Place | When / weather | Checks |
|---|---|---|---|
| 1 | `lyud.Europa.GoHatch` (sand 11 m down) | noon clear; overcast; dusk; night | shafts looking up, caustic web on the bed, bed dimmed by depth, greyer under cloud |
| 2 | `lyud.Europa.GoRoom`, airlock flooded | any | unchanged from before (lamps light it) |
| 3 | Topi `topi_dunes`, `topi_path` | day | marram tussocks with straw leaves, ripples in patches |
| 4 | `ural_bank` | 23:30 (`lyud.Topi.Night 1`) | board, towels, stakes readable, soft ripples |
| 5 | plain_block, ribbon_corner_block, capsule_cluster street doors | day and dusk | benches, lamps (opal bowl, no orange by day), urns, doorsteps, house numbers, doors clear |
| 6 | a W2-W5 lane at a terrace wall foot | day and night | concrete lamps with cobra hoods, kerb, gullies, lenses glowing |
| 7 | school courtyard west wing; stacked_boxes front (P-T3H2); wave_tower arcade; lighthouse door | day | every bench has a board, residents sit on it, no bench at a door |
| 8 | club stair from map (20,300) up to the alley | day | walkable all the way, ground under every tread |
| 9 | `Dev.Tp cliff_stair`, `Dev.Tp city.p_pier` | day | land at the stair head on its axis; outside on the pier deck |
| 10 | the bandstand on the square | day | walk up the front steps |
| 11 | `lyud.North.Fire 1`, 1-3 m; a festival or circle bonfire | dusk and night | warm pool of light, no blown-out frame |
