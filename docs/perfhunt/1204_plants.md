# Optimization pass 2026-12-04: plants, forest, terrain, city (branch `perf1204/plants`)

Written in the cloud by reading: nothing here was compiled or run in Unreal. Paths are relative to
`unreal/Lyudmilovsk/Source/Lyudmilovsk/`. No file a `tools/*/run.sh` suite compiles was touched (the suites use
`PlantModel`, `PlantHerb`, `PlantAlga`, `PlantSpecies*`, `GardenModel`, `TerrainGen` only), so no suite was run;
`tools/check_console_names.py` (772 names, no duplicate) and `tools/check_scalability.py` (with an empty stand-in for
the engine's file: every new `lyud.*` key is set at all five levels and carries `ECVF_Scalability`) pass.

## Fixes

| # | Where | What it removes | Risk | How to check in a run |
|---|---|---|---|---|
| 1 | `Private/Plants/TreeBakeCache.cpp` `Tick` (sweep), `Request`, `Touch`, `Finish`; `Public/Plants/TreeBakeCache.h`; `Private/Plants/ForestFloor.cpp` `Tick` (Touch) | The cache never let a baked kind go: a full mesh (up to four LODs) plus four MIDs for every (species, seed, age, first LOD) ever asked for, until the world ended. Now a kind nobody asked for in `lyud.TreeBake.KeepSeconds` (600 s; 0 = never) is dropped, checked every 10 s. Only the cache's reference goes: a component still drawing the mesh keeps it and its materials. Versions come from one counter, so a kind baked again is always taken by its users. | Medium. A lone tree that stood near the camera (in full detail, not asking for its bake) for 10 min bakes again when it goes far, and stays in full detail for those seconds. | `lyud.ForestFloor.Debug 1` prints "N kinds baked (H held, L let go ...)". Dev panel age slider or a time-lapse: "held" stops growing, memreport's StaticMesh count levels off. |
| 2 | `Private/Plants/ProceduralForest.cpp` `SyncBakes`, new `lyud.Forest.MinLod` | Weak hardware: the forests' kinds are baked without their nearest LODs (the cache's existing `FirstLod` kinds, as lone far trees use). LOD 0 is most of a kind's memory (the game holds ~13 GB, mostly baked trees) and of the triangles near the camera. Default 0 = as before; Low 1; phones 1 (Low 2). | Low at the default (same call, same key). At Low the nearest trees are LOD 1 (limbs, a third of the leaf clusters). | `scalability 0` in the forest: after the rebake (seconds) `stat rhi` triangles and memreport drop; back to 3 bakes the full kinds again. |
| 3 | `Private/Plants/ProceduralPlant.cpp` `OnConstruction` | A plant spawned in a running game was shaped twice: `OnConstruction` built it in full detail (skeleton, wood ~50 ms for a grown tree, a ground trace per metre under the crown, fallen fruit actors), then `BeginPlay` shaped it again, often as its bake. Now only `BeginPlay` shapes it (the path placed plants always took). Per spawn: city trees (hundreds, streamed in nearest first), garden plants, yard bushes, station planters, forest live trees. | Medium-low. Guarded by `World->HasBegunPlay()`, so spawns during the first BeginPlay round keep the old path. Side effect (a fix): the ground under a snapped plant is now traced after the snap, not before. | Walk into the town at the start of a game: fewer "Plant: re-shaping ... took N ms" lines and shorter hitches as trees appear; trees look the same. |
| 4 | `Private/Plants/ProceduralForest.cpp` `UpdateLive`, `LiveShaped`; `ProceduralPlant.cpp` `BeginPlay`, `Tick`, end of `Apply`; `TreeBakeCache` `NoteBusyFrame` | The forest's live-tree swap built everything inside `FinishSpawning` in one frame (twice, see 3). Now: frame N makes materials, skeleton and leaf meshes; a later frame builds the shape (wood, leaves, litter, fruit) inside the plants' shared `lyud.Plants.ShapeBudgetMs`; the bake cache finishes no mesh in those frames. The baked tree stays visible until the plant tells its forest it stands, so the swap is still within one frame. | Medium. New two-step path; if the notification were missed a baked tree would stay drawn over its live twin. | `lyud.Forest.LiveMaxSpeed -1`, walk through an orchard part of a forest with `stat unit`: the swap hitch is roughly halved and split in two frames; no tree vanishes or doubles. `AProceduralForest::DescribeState` live counts as before. |
| 5 | `Private/Plants/ProceduralPlant.cpp` `GroundAt` | The ground grid under a tree (up to 61 x 61 line traces) was traced whole in the frame the tree was first shaped; now each cell is traced when a lying or falling leaf first needs it. Same cells, same values; most of the year a handful of traces. | Low. | Summer: a tree turning from bake to full detail no longer shows ~3700 `PlantLitterGround` traces in Insights. Autumn litter lies on the ground as before. |
| 6 | `Private/Plants/TreeBakeCache.cpp` `EnsureSpeciesMeshes`; `ProceduralPlant.cpp` `EnsureMeshes` | Every plant built its own leaf-cluster, single-leaf, fruit and blossom mesh and painted its own flower atlas, though they depend on the species alone. In a game world the bake cache makes them once per species (the editor keeps per-plant ones). Removes four mesh builds and a texture paint per plant, and hundreds of duplicate meshes. | Low-medium. Shared meshes now live as long as the world. | memreport: `SM_Leaves_*`, `SM_Leaf_*`, `SM_Blossom_*` appear once per species, not once per tree. Trees, fruit and blossom look the same. |
| 7 | `ProceduralForest.cpp` `ApplyQuality`, new `lyud.Forest.ShadowSway`; `ProceduralPlant.cpp` `Tick` | Weak hardware: with wind in the vertices the virtual shadow map redraws the shadow of every tree inside the wind distance every frame ("forests cast no shadow" was -24% in the forest segment). 0 keeps those shadows cached (`ShadowCacheInvalidationBehavior::Static`, the switch the vines use); the trees still sway. Low and Medium 0, High and up 1 = as before. Lone plants take it too. | Low at the default (nothing touched). At 0 the shadows do not follow the sway. | `lyud.Forest.ShadowSway 0` in the forest at Epic with `stat gpu`: the shadow depths pass drops; shadows stand still. |
| 8 | `Private/Plants/ForestFloor.cpp` | `lyud.ForestFloor.Shadows` had no `ECVF_Scalability` and was read only when the kinds were built. Now a level sets it (Low 0) and a change is taken live, once. | Low. | `scalability 0`: logs, stumps and boulders stop casting shadows; `scalability 3` brings them back. |
| 9 | `ProceduralPlant.cpp` `WantsSummary`, new `lyud.Plants.DetailScale` | Weak hardware: a lone tree is drawn in full (own wood mesh, thousands of leaf-cluster instances, shadows) within its `SummaryDistance` (150 m by default, 35 m in the town). The knob scales that distance: Low 0.4, Medium 0.65, High and up 1 = as before. | Low at the default. | `lyud.Plants.DetailScale 0.4` in the town: trees past 14 m are their bakes; triangles drop. |
| 10 | `Private/World/LyudCityBuilding.cpp`, `Private/World/AcademToggle.cpp` | `lyud.City.LampBudget` (town room point lights at once) and `lyud.Academ.LampShadowCm` (Academgorodok lamps cast shadows only near the player) existed and were read live but no level set them. Now `ECVF_Scalability`: Low 8 lamps / 12 m, Medium 16 / 25 m, High and up 24 / all (as before). | Low. | Night in the town at Low: at most 8 room lamps light the street; Academ lamps farther than 12 m light without shadows. |

`Config/DefaultScalability.ini`: the new keys sit in their groups at all five levels (`[FoliageQuality@*]`:
`lyud.Forest.MinLod`, `lyud.Forest.ShadowSway`, `lyud.ForestFloor.Shadows`, `lyud.Plants.DetailScale`;
`[EffectsQuality@*]`: `lyud.City.LampBudget`; `[ShadowQuality@*]`: `lyud.Academ.LampShadowCm`, which adds the sections
@2, @3 and @Cine). `Config/IOS/IOSScalability.ini` and `Config/Android/AndroidScalability.ini`: one block of five
`[FoliageQuality@*]` sections with `lyud.Forest.MinLod` (2, 1, 1, 1, 1). `docs/graphics.md` has the table rows.

## Places to check first in the Mac build (written without a compiler)

- `ProceduralForest.cpp` `ApplyQuality` and `ProceduralPlant.cpp` `Tick`: `GetDefault<UInstancedStaticMeshComponent>()->ShadowCacheInvalidationBehavior`
  compared with and assigned to a component's member (public `UPrimitiveComponent` property of type
  `EShadowCacheInvalidationBehavior`; the vines and the Topi assign `::Static` to it already). If the member is a
  `TEnumAsByte` the comparison may need a cast.
- `TreeBakeCache.cpp` sweep: `KeepAlive.RemoveSingleSwap(Old.Wood, EAllowShrinking::No)` with a
  `TObjectPtr<UMaterialInstanceDynamic>` (the same call already compiles with a `TObjectPtr<UStaticMesh>`), and
  `It.RemoveCurrent()` on `TMap<FTreeBakeKey, FTreeBaked>`.
- `TreeBakeCache.h`: `NoteBusyFrame()` uses `GFrameCounter` inline (CoreMinimal); `FTreeSpeciesMeshes` holds
  `TObjectPtr`s of forward-declared classes (as `FTreeBaked` does).
- `ProceduralPlant.cpp`: new include `Plants/ProceduralForest.h` and `Cast<AProceduralForest>(GetOwner())`;
  `World->HasBegunPlay()` in `OnConstruction` (used the same way in `Weather/LyudWind.cpp`); the lambda in `GroundAt`
  uses `SCENE_QUERY_STAT` inside it.
- `ForestFloor.cpp` `Tick`: two new range-fors named `K` over `Kinds` at function scope level (no outer `K` there).

## Left open

- **Baked trees' memory at the default level** (`docs/benchmark.md`: ~13 GB, mostly baked trees; measured in the
  editor's `-game`, which keeps CPU copies of every vertex buffer; a packaged build should hold far less: measure with
  `memreport -full`). If a packaged build is still heavy: bake forest kinds with `lyud.Forest.MinLod 1` and swap the
  nearest trees for a shared full-detail instance set, or cut LOD 0's leaf clusters (`PlantMeshes.cpp:1375`, `Lods[0]`).
- **Forest shadows by distance.** LOD 2 and 3 of a bake already cast none (`PlantMeshes.cpp:1461`), so shadows end near
  55 m (sooner below High through `r.StaticMeshLODDistanceScale`). A per-level cut at LOD 1 needs a section flag flipped
  on live render data or a rebake: not done blind.
- **`AProceduralForest::Scatter`** (`ProceduralForest.cpp:252`): every forest traces every tree at BeginPlay (~108k
  line traces at the start of the level, each against an ignore list of every plant, fruit, grass and forest actor).
  Spreading it over frames or tracing `ECC_WorldStatic` by object type needs a look in the level.
- **Wanted bakes nobody wants any more** (`TreeBakeCache.cpp` `Wanted`): after a time-lapse or a change of
  `lyud.Forest.MinLod` mid-bake the queued kinds are still made (then let go 10 min later). Dropping a queued job needs a
  last-asked time per queued key.
- **Wood mesh of a far lone tree** stays in memory after it turns into its bake (`ProceduralPlant.h` `WoodMesh`);
  freeing it costs the ~50 ms rebuild on the way back. Needs measuring.
- **13 MIDs per lone plant** made at the first shape even when it is only ever its bake (`ProceduralPlant.cpp:352-375`):
  could be made on the first full-detail shape. Small memory each, hundreds of plants.
- **PL-13** (a MID per fallen fruit) and **PL-17** (`LyudPrefetch` holds every body until the world ends) stay as in
  `docs/perfhunt/plants.md`.
- **Level values to measure on the Mac**: `lyud.Forest.ShadowSway 0` at High (the look may be acceptable and the gain
  is the largest of the new knobs), `lyud.Forest.Shadows 0` at Low, `lyud.TreeBake.KeepSeconds` shorter at Low.

## Static raw UObject pointers kept across world reloads

None in this area (`Garden/LyudGarden.cpp:530,555` and `Terrain/LyudTerrain.cpp:30` are already weak). Elsewhere, for
their owners:

- Rooted with `AddToRoot` (safe across reloads; they hold their objects for the whole process):
  `Sea/SeaLifeMeshes.cpp:226,258,275,296,360,377,394,432,489` (root at `:167`), `LyudGoodsItem.cpp:41`,
  `People/LyudYardGames.cpp:50`, `Kite/LyudKite.cpp:116`, `Weather/LyudWindsock.cpp:77`,
  `Sailing/LyudDinghyBuild.cpp:66,91,107`, `Sailing/LyudDinghyCrew.cpp:100`.
- Not rooted themselves: `Kite/LyudKite.cpp:121` and `Weather/LyudWindsock.cpp:82` (`static UMaterialInterface* Basic`,
  the engine's basic material: alive only as the parent of the rooted MIDs made from it, so safe once one exists),
  `Sailing/LyudDinghyBuild.cpp:126` (`Foam`) and `Sailing/LyudDinghyCrew.cpp:57` (`Found`, rooted only on its fallback
  branch at `:72`): check that every branch roots or re-finds them. `Bikes/HeroBike.cpp:448` is a native `UClass`
  (never collected).

## Gameplay bugs and dead code noticed (not touched)

- `Private/Plants/ProceduralForest.cpp:314-317` `Rebuild`: `const FVector Home = GetActorLocation(); ... (void)Home;`
  is dead.
- `Public/Plants/ProceduralForest.h:177` `Applied` (counted at `ProceduralForest.cpp:370`, never read).
- `Private/Home/LyudHeroRoom.cpp:700-715`: the room's pot plant is shaped by `FinishSpawningActor` and then again in
  full by `SetDevTime` -> `Refresh` right after (a third build before this pass, a second now).
- `Private/Plants/ProceduralPlant.cpp` `SyncFallenFruit`: fallen fruit actors of a tree that has turned into its bake
  stay in the world (noted as PL-05 before; the pick trace is gated, the actors are not removed).
