# Epic against Low in the forest (2026-12-22)

Static reading in a Linux container: no engine, nothing measured here. Branch `perf-1222-epicforest`, from
`perf-1222-r4` (the round-4 forest knobs and bench variants). Read with
[render_forest_1222.md](render_forest_1222.md), which this builds on.

**Where it starts** (Mac M5 Max, Metal, editor `-game` offscreen 1280x720, `tools/bench.sh`): forest segment median
**Epic 75.7 ms, Low 23.4 ms**: a gap of **~52 ms**. Whole route at Epic: median 25.6, p95 68.8 (the p95 is the forest).
Older A/B in one process (2026-10-21, Epic, forest): no trees -86% (8.2 ms left), no forest shadows -10..-22 ms, trees
past 300 m culled -5..-14 ms, no Lumen ~0..-10%, 67% screen ~0..-10%, render = GPU = frame in every pass (GPU or
geometry bound, not pixels).

## What a level changes in the forest

Engine values are from the engine's `BaseScalability.ini` as published for UE 5.x (a copy is at
[this gist](https://gist.github.com/AltimorTASDK/2c59a9f2a69ede0c3ea2c17da0d4830b); 5.8's own file may differ in
detail: `tools/check_scalability.py` reads the installed one on the Mac). The game's values are
`Config/DefaultScalability.ini`. Only what touches the forest segment is listed (no people, sea or town there).

Distances below are for the forest's trees: draw distance 500 m x `r.ViewDistanceScale`; LOD 1 / 2 / 3 from ~27 / ~98 /
~267 m at Epic (screen size R/d against the engine's ~1.78 R/d at 90 degrees, `PlantMeshes::FinishTreeBake`), divided by
`r.StaticMeshLODDistanceScale` and multiplied by `lyud.Forest.LodDistanceScale` (read at bake). **LOD 2 and 3 (cards)
cast no shadow** (their sections' `bCastShadow` is off), so the shadow casters are the LOD 0 and LOD 1 trees only.
Tree counts assume ~200 m² a tree (render_forest_1222.md): a 90-degree view holds ~3 trees to 27 m, ~35 more to 98 m,
~240 to 267 m and ~700 to 500 m; the shadow casters are all round the camera (~150 trees to 98 m at Epic).

"Share" is what Epic's forest frame would lose with that one setting at Low's value, alone, in ms of today's 75.7.
The shares overlap (two settings that both shrink the shadow pass each take a part of a pass that the other already
made smaller), so their sum is more than the gap. Confidence is in the size, not in the mechanism.

| # | setting (group) | Low | Epic | what it changes in the forest | share at Epic | conf. |
|---|---|---|---|---|---|---|
| 1 | `r.StaticMeshLODDistanceScale` (View distance) with the bake-time `lyud.Forest.LodDistanceScale` 0.75 and `lyud.Forest.BakeFirstLod` 1 (Plants) | 1.4, 0.75, no LOD 0 | 1, 1, LOD 0 | Low's trees: LOD 1 from the camera (no LOD 0 at all), cards from ~53 m instead of ~98, LOD 3 from ~143 m instead of ~267. Main view: ~3 trees at LOD 0 (~60% of a kind's triangles) and ~35 at LOD 1 at Epic against ~11 at LOD 1 at Low. **Shadows: casters to ~98 m all round (~150 trees, the near ones at LOD 0) at Epic against ~42 LOD 1 trees to ~53 m at Low**: ~4x the shadow triangles, drawn into every clipmap level they touch, every frame (they sway). | **14-20 ms** (of it `lod14` alone ~6-9) | medium |
| 2 | `r.ViewDistanceScale` (View distance; the engine's 0.4 / 1) | 0.4 | 1 | Forest draw distance 200 m against 500: the ~700 LOD 3 trees past 267 m and ~110 LOD 2 trees past 200 m go. Also the floor's and grass's cull distances x 0.4, the wind distance (75 x 0.4 = 30 m, but `lyud.Forest.StillTiles` keeps whole tiles swaying out to ~105-120 m at both levels). The 2026-10-21 cull300 (-5..-14 ms) bounds the far band: far trees are cheap. | **8-13 ms** | medium |
| 3 | Sun's virtual shadow map resolution (`r.Shadow.Virtual.ResolutionLodBiasDirectional` / `...Moving`, Shadows) | +1, +1 | -1.5, -1.5 (engine Epic) | 2.5 clipmap levels coarser at Low: each level is half the texel density, so a quarter of the pages for the same ground; fewer fine levels round the camera hold pages, and every swaying caster is drawn again into each level that holds pages it covers ([VSM docs](https://dev.epicgames.com/documentation/en-us/unreal-engine/virtual-shadow-maps-in-unreal-engine): "each -1 doubles shadow resolution, at a performance cost"; non-Nanite geometry is much more expensive to draw into VSM pages than Nanite). Low also caps the pool at 1024 pages (Epic 4096). | **5-10 ms** | medium-low |
| 4 | Soft shadows (`r.Shadow.Virtual.SMRT.RayCountDirectional` / `SamplesPerRayDirectional`, Shadows) | 0 / 2 (engine) | 8 / 4 (engine) | Per pixel: the shadow projection's ray march through the VSM. Pixels are cheap here (sp67 ~0), but 8 x 4 samples on every lit pixel of a sunlit wood is not nothing. | **1-3 ms** | medium |
| 5 | `lyud.Forest.ShadowRigid` (Shadows) | 1 | 0 | Low's tree shadows ignore the wind: the near tiles' casters may stay cached. **UE 5.7+ caveat**: `r.Shadow.Virtual.UseReceiverMaskDirectional` (default 1 since 5.7) leaves every dynamic page uncached ([forum, Epic's answer](https://forums.unrealengine.com/t/constant-invalidation-of-vsm-dynamic-shadows-in-5-7-0/2686534)); a Movable primitive that stops updating moves to the static cache ([VSM docs](https://dev.epicgames.com/documentation/en-us/unreal-engine/virtual-shadow-maps-in-unreal-engine)), so whether Rigid makes a swaying ISM count as still is what `rigid1` and `rmask0` tell. | **0-6 ms** | low |
| 6 | Cloud shadow map (`lyud.Sky.CloudShadowRes` / `ExtentScale` / `Samples`, Shadows) | 0.5 / 0.5 / 0.5 | 1 / 1 / 1 | The clouds' shadow map ray-marched every frame (the Mac's first read at Low before these knobs: VolumetricCloudShadow ~4 ms everywhere). At Epic full size: a quarter of the texels and half the samples at Low. | **2-4 ms** | medium-low |
| 7 | `lyud.Forest.ShadowDistance` (Shadows) | 120 m | 0 (every tile) | Tiles whose nearest tree is past 120 m stop casting. Past ~98 m every tree is LOD 2+ (no shadow section), so at Epic this only takes the far tiles' components out of the shadow views (render-thread setup, GPU instance culling per clipmap level): **nothing on screen changes at 90 degrees** (see fix C for binoculars). | **0.5-2 ms** | low |
| 8 | Lumen GI (Global illumination) | off, distance field AO (trees not in the distance fields) | Lumen at the engine's High (screen probes, downsample 32) | Per pixel: screen probe gather and short-range AO over the foliage; trees are out of Lumen's scene (`bAffectDynamicIndirectLighting` off), so no card captures. 2026-10-21 nolumen: ~0..-10% (GI and reflections). | **2-4 ms** | medium |
| 9 | Lumen reflections (Reflections) | SSR quality 1 | Lumen reflections, foliage traced only below roughness 0.2 | Mostly the reflections' screen tiles; foliage is rough and skipped. | **0.5-1.5 ms** | medium |
| 10 | Render resolution and TSR (Anti-aliasing: the game's Auto, `LyudGraphics.cpp`; engine TSR lines) | 50% of 720p, TSR history 100%, update quality 0 | 75%, history 200%, update quality 3 | 2.25x the pixels at Epic for every per-pixel pass (base pass shading, shadow projection, Lumen, post), and TSR keeps 4x the output's pixels. sp67 (2.2x fewer pixels) gave -2..-10% in October. | **4-7 ms** | medium |
| 11 | Plants: forest floor (`lyud.ForestFloor.Density`, `.Shadows`) | 0.5, no shadows | 1, shadows | Logs, stumps, boulders, branches as hierarchical instanced components within ~30 m, each drawn again per shadow view at Epic; half as many at Low. (A density change reaches only cells laid out after it: the in-process pass underreads it.) | **1-3 ms** | low |
| 12 | Plants: grass (`lyud.GrassDensity`) | 0.4 | 1 | Little grass inside the old forest; no shadows either way. | **0-1 ms** | medium |
| 13 | Plants: live trees (`lyud.Forest.MaxLive`) | 3 | 10 (the forest's) | Fruit trees within 18 m swapped for live procedural plants. 2026-10-21 nolive: ~0 on the ground. | **0-1 ms** | medium |
| 14 | Plants: seeds per species (`lyud.Forest.Variants`, next start only) | 1 | 3 | A third of the kinds: each kind is one ISM per tile, so a third of the components, draw commands (x 4 sections x passes x clipmap levels) and instance-culling dispatches. The GPU's triangles are the same. Counts if the render thread or command setup is part of the bound. | **0.5-3 ms** | low |
| 15 | Plants: wind (`lyud.Forest.WindDistance`) and motion vectors (`lyud.Plants.WindVelocity`) | 75 (x 0.4 = 30 m), 1 (trees only) | 120 m, 2 (trees, grass, floor) | Per-instance wind off past the distance (vertex work); whole tiles stay WPO within the StillTiles reach at both levels (~105 / 120 m), so velocity and the VSM see the same tiles. Velocity 1: grass and floor drop out of the velocity pass. | **0.5-2 ms** | medium |
| 16 | Clouds' ray-march samples (`lyud.Sky.CloudSamples`, Effects) | 0.5 | 1 | Per pixel of sky through the canopy (and the sky light's capture). | **0.5-1.5 ms** | medium |
| 17 | Engine Effects (sky atmosphere sample counts, translucency lighting volume 24 vs 64, scene colour format, refraction) | engine Low | engine Epic | Small fixed costs; no volumetric fog (the fog component has it off, `unreal/scripts/import_scene01.py`). | **0.3-1 ms** | medium |
| 18 | Post process (engine: motion blur quality 0 vs 4, bloom 4 vs 5, tonemapper, DOF, lens flares, `r.LightShaftQuality` 0 vs 1) | engine Low | engine Epic | Fixed per-pixel post passes at the output size. | **0.5-2 ms** | medium |
| 19 | Textures (pool 300 vs 700 MB, mip bias 1), Shading (engine) | | | Nothing a frame in the forest once streamed. | **~0** | medium |

**Adding up.** Midpoints of the solo shares come to ~60 ms against a 52 ms gap: as expected with overlapping cuts
(rows 1, 3, 5 and 7 all shrink the same shadow pass; 1 and 2 the same main-view geometry). Grouped: **the forest's
geometry in the shadow pass ~20-25 ms**, **the main view's tree geometry ~12-18 ms** (rows 1, 2, 14), **pixels ~8-12 ms**
(rows 4, 8, 9, 10, 16-18), **clouds' shadow ~2-4 ms**, **floor/grass/wind ~2-5 ms**.

**Unexplained / not modelled** (~5 ms either way): the triangle counts per LOD are assumed, not read (the `TREEBAKE`
verbose log line gives them); whether 5.8 picks a non-Nanite instance's LOD for a VSM clipmap view from the main view
(assumed); the render thread's share (render = GPU = frame says GPU-bound, but Metal's render thread waits on the GPU);
Low's own 23.4 holds ~6-8 ms that does not depend on the level (the October no-trees forest was 8 ms at Epic).

## One run on the Mac: `tools/bench_gfx.sh epicforest`

```sh
cd ~/projects/lyudmilovsk-wt/<worktree on perf-1222-epicforest>   # built (tools/wait_ubt_queue.sh), nobody playing
tools/bench_gfx.sh epicforest
```

- **One process, Epic, the forest segment only**, 45 passes (base + 44 variants), every pass twice
  (`ROUNDS=2`, the second round in the same order: drift shows as round 1 against round 2). Each run stands 6 s
  (`SETTLE`; a view distance change resends the world's instanced meshes over frames, a forest change re-creates tiles)
  and records the 16 s walk: 90 runs of ~23 s = **~35 min**, plus the start (load, forest bake ~1.5-3 min, one fast
  warm-up flight): **~40 min**. bench.sh's watchdog is raised to 70 min for the set.
- Results: `bench/results/<machine>/<date>_<commit>_gfx.json` (written after every run, so a stop keeps what ran);
  `bench_report.py --passes` prints each pass against base with the change in ms and **"of gap"**: the share of the
  base-to-`lowall` difference that pass recovers. The per-run CSVs (`-LyudBenchCsv -csvGpuStats`, the VSM CSV
  category on) go to `Saved/Profiling/CSV`, one per run in pass order: GPU time per pass (PrePass, BasePass, Velocity,
  ShadowDepths, Lumen, TSR...) **for every variant**. `CSV=0` leaves them out.
- **Counters for the baseline**: the pass `basestats` is base again, its first run traced for Unreal Insights
  (`Saved/Profiling/bench_basestats.utrace`; channels cpu, gpu, frame, bookmark, counters, stats) with `stat initviews`,
  `stat scenerendering`, `stat instanceculling` on and the VSM stats on (`r.Shadow.Virtual.ShowStats 1` and
  `r.Shadow.Virtual.Stats 1`, whichever 5.8 has; the unknown one is ignored). Read from it: processed / frustum-culled /
  occluded primitives, mesh draw commands, instance-culling counts, the VSM's pages allocated / cached / invalidated and
  non-Nanite instances drawn / culled, and the render thread's scopes (InitViews, shadow setup) against WaitForGPU.
  Its frame times read high (tracing): compare base with base, not with basestats.

What each pass sets and what its result means:

| pass | sets | if it saves a lot | if it saves ~0 |
|---|---|---|---|
| `lowall` | all ten groups at Low (`sg.*Quality 0`) | the reference for "of gap". Expect ~28-35 ms, above Low's own 23.4: what only a start changes is missing (rows 1's bake part, 14), and Epic's allocations stay | (impossible unless the groups did not apply: check the log's `BENCH run` lines) |
| `lowallbake` | `lowall` + `lyud.Bench.ForestMinLod 1` + `r.StaticMeshLODDistanceScale 1.87` (1.4 / 0.75: Low's bake-time LODs as a stand-in) | should come near 23.4; the remainder is `lyud.Forest.Variants` (row 14) and Epic's leftover allocations | |
| `notrees`, `noshadow` | no forests / no forest shadows | the forest's whole cost and its shadow pass's, today | |
| `vd0` `sh0` `gi0` `refl0` `fol0` `fx0` `pp0` `aa0` `tex0` `shade0` | one group at Low | the group to open (rows below) | the group can stay as it is |
| `vds04` | `r.ViewDistanceScale 0.4` | far trees cost more than cull300 said: an impostor or a cheaper LOD 3 is worth it | far trees are cheap; the cost is near (rows 1, 3) |
| `lod14`, `lodlow`, `minlod1` | LOD scale 1.4, 1.87, no LOD 0 | near geometry and its shadows are the bound (row 1) | |
| `fdist90` | forest draw 450 m | (a candidate, visible at the edge) | |
| `vsmbias1`, `smrt0`, `fshadow120`, `rigid1`, `cloudsh05` | Shadows' parts one by one | split of `sh0` | |
| `still0` | `lyud.Forest.StillTiles 0` | StillTiles works (it is on at every level since round 4: this is its saving, reversed) | the far tiles were cached already, or 5.8's receiver mask keeps dynamic pages uncached anyway |
| `wind75`, `wind90`, `wvel1`, `wvel0` | wind distance / motion vectors | per-instance wind or the velocity pass matters | |
| `maxlive3`, `grass04`, `floor05`, `floorsh0`, `clouds05` | Plants' and Effects' parts | | |
| `sp50`, `tsr100` | 50% resolution / TSR history 100% | the pixel share (row 10) | |
| `vsmbias10`, `smrt4`, `shadowlod2`, `coarse0`, `rmask0`, `fshadow130`, `occl1` | candidate fixes (below) | adopt it if it is invisible | drop it |

Not in the set (a crash would end the whole run; run them alone, e.g. `tools/bench_gfx.sh occlq ezp1` with
`SEGMENTS=forest`): `occlq` (`r.InstanceCulling.OcclusionCull 1` + `r.InstanceCulling.OcclusionQueries 1`, the
experimental per-instance queries; a forum report says OcclusionCull alone did nothing without them,
[forum](https://forums.unrealengine.com/t/instance-culling-after-being-enabled-does-not-seem-to-do-anything/2016311)),
`ezp1` (`r.EarlyZPass 1`: masked leaves out of the depth prepass; on a tile-based GPU a masked prepass draws the
canopy's alpha test twice; whether 5.8 changes this at run time and what it does to velocity and Lumen is not known).

Harness changes (`LyudBenchmark.cpp`, commit 9111dc105): a pass that set a group (`sg.`) is followed by the preset
applied again, forced; `-LyudBenchRunSettle=`; the JSON written after every run; `-LyudBenchTracePass=` /
`-LyudBenchTraceChannels=`. Existing sets are unchanged (`tools/bench_gfx.sh` with no arguments runs the same list).

## Candidate fixes for Epic (none changes today's look without an ini line)

Look-neutral by mechanism, to adopt only after the run shows a gain:

- **A. `r.InstanceCulling.OcclusionCull=1`** (`occl1`, at every level; preview in 5.4's code, `ECVF_RenderThreadSafe`
  ([cvar wiki](https://indxzero.github.io/ue544cvarwiki/articles/r.instanceculling.occlusioncull))): GPU HZB culling of
  non-Nanite instances, the trees behind trunks and the upland's hills. Same image (one-frame HZB lag at fast turns).
  Line for `[SystemSettings]` in DefaultEngine.ini (below).
- **B. `r.Shadow.Virtual.UseReceiverMaskDirectional`** (`rmask0`): 5.7's default 1 redraws every dynamic page every
  frame for the receivers in view; 0 is 5.6's caching. Either is correct; keep whichever is faster here.
- **C. `lyud.Forest.ShadowDistance` 130 m at High, Epic and Cinematic** (`fshadow130`): tiles whose nearest tree is past
  130 m stop casting; every tree there is LOD 2+ at a 90-degree view and casts nothing anyway. **Not invisible under the
  binoculars** (5x zoom: LOD 1 then reaches ~490 m, `LyudGameScreen.cpp` `BinocularsZoom`): adopt only with a
  field-of-view-aware distance (the forest's check would take the player camera's FOV: D = 130 m / tan(FOV/2), and look
  again when the FOV moves >10%). Proposed knob `lyud.Forest.ShadowPastLod`, not written: the gain must first show.
- **D. `lyud.Forest.WindDistance` 90 at Epic** (`wind90`, now 120): the material's wind is zero past 90 m, a leaf's
  flutter a few mm; a sway frozen at 85-90 m is under 0.3 px at 720p x 75%. Vertex work only, so a small gain.
- **E. `r.Shadow.Virtual.NonNanite.IncludeInCoarsePages=0`** (`coarse0`; the VSM docs: leaving non-Nanite geometry out
  of coarse pages "can often give a large performance gain"): coarse pages serve far receivers, translucency and fog
  (no volumetric fog here); near-invisible, check the far valley's shadows from the overlook.

Near-invisible at Epic, to judge by eye after the numbers:

- **F. VSM bias -1.0 instead of -1.5** (`vsmbias10`): half a level coarser; Epic's 8-ray soft shadows blur the
  difference except at contact.
- **G. SMRT 4 rays** (`smrt4`): noisier penumbrae, TSR-filtered.
- **H. `r.Shadow.LODDistanceFactor 2`** (`shadowlod2`): shadows from LOD 1 from ~13 m; leaf shadow pattern changes
  near the camera. Probably visible in dappled light.
- **I. TSR history 150%** (`tsr100` bounds it).

Visible (Low/Medium only): `vds04`, `lod14`/`lodlow`, `fdist90`, `rigid1` (shadows stand still while trees sway),
`wvel1` (grass smears under TSR).

Not done here (bigger work, measured first): an impostor / octahedral LOD 3 for the ~700 far trees (if `vds04` is
large); splitting the 260 m tiles' kinds into a near and a far component so a near tile's far instances leave the
velocity pass and the dynamic shadow layer (if `still0` is large but `rigid1` small); Nanite for the baked trees.

### Proposed ini lines (for the owner of Config/DefaultScalability.ini; only after the run)

```ini
; Config/DefaultScalability.ini
; D: invisible (the material's wind ends at 90 m); the other levels keep theirs
[FoliageQuality@3]
lyud.Forest.WindDistance=90

; F (if vsmbias10 gains a lot and the contact shadows hold)
[ShadowQuality@3]
r.Shadow.Virtual.ResolutionLodBiasDirectional=-1.0
r.Shadow.Virtual.ResolutionLodBiasDirectionalMoving=-1.0
```

The engine switches A, B and E are most likely not scalability variables (OcclusionCull is `ECVF_RenderThreadSafe |
ECVF_Preview` in 5.4's code; the other two are assumed alike, check with `help`): a scalability line for a variable
without `ECVF_Scalability` is dropped with an ensure (docs/graphics.md). They go to `Config/DefaultEngine.ini`, every
level alike, which suits switches that change nothing on screen:

```ini
[SystemSettings]
; A (if occl1 gains and shows nothing)
r.InstanceCulling.OcclusionCull=1
; E (if coarse0 gains and the overlook's far shadows look the same)
r.Shadow.Virtual.NonNanite.IncludeInCoarsePages=0
; B (only if rmask0 gains)
r.Shadow.Virtual.UseReceiverMaskDirectional=0
```

Check each engine name exists in 5.8 with `help <name>` first.
