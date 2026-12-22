# Render thread and GPU in the forest (2026-12-22, round 4)

Static reading of Source, the materials' scripts and the benchmark results, in a Linux container (no engine, nothing
measured here). Branch `perf-1222-r4-forest`, from `integrate-1222` + the fallen fruit fix (`perf-1222-fruit`); the
forest floor's commits of `perf-1222-floor` (PR #122) are not in it and not redone.

Facts it starts from (1280x720, `tools/bench.sh`): Low route median 15.8 ms, forest segment 27.4 ms, overlook 21.2,
game thread ~3-5 ms; Epic forest 70-80 ms.

## What the old numbers already say

From `bench/results/Mac17-7-AppleM5Max/20261021-112444_a7c276c-dirty_forest.json` (Epic, 720p, two rounds; forest
segment, frame / render / GPU median, ms):

| pass | round 1 | round 2 |
|---|---|---|
| base | 54.2 / 55.1 / 55.7 | 67.2 / 67.8 / 68.3 |
| notrees | 8.2 / 8.2 / 7.0 | 8.3 / 8.2 / 7.7 |
| noshadow | 47.1 / 47.7 / 47.9 | 44.9 / 45.5 / 46.0 |
| cull300 | 58.0 | 52.7 |
| nolumen | 64.0 | 58.6 |
| sp67 (67% of the pixels) | 56.2 | 53.2 |
| csm | 95.0 | 93.6 |

- **Render, GPU and frame are the same number in every pass and segment** (RHI 1.4 ms). On Metal the render
  thread's time includes waiting for the GPU, so "render-thread bound" is not proven by `stat unit` alone: the same
  reading is what a GPU-bound frame gives. First thing to confirm (below).
- **Fewer pixels gain nothing** (sp67: -2..+4%): the forest is not bound by its pixels (masked overdraw, Lumen per
  pixel) but by its geometry and the number of passes it is drawn in.
- The trees are the whole cost (notrees: -86%); their shadows are 10-22 ms of it (noshadow); Lumen ~5%.

## The forest as the renderer sees it

- ~345 tiles, each ~4-12 plain instanced components (ISM, not HISM: GPU per-instance culling and LOD; the component
  itself is distance-culled by `LyudDraw::FitInstanced`). Every kind has 4 material sections (Wood, Leaf, Card, Bloom)
  across 4 LODs: ~10 mesh draw commands per component per pass, whether or not any of its instances survive the GPU cull.
- LOD distances (forest `LodDistances` 15 / 55 / 150 m, screen size R/d; the engine's screen size is ~1.78 R/d at a
  90-degree view): LOD 1 from ~27 m, LOD 2 (cards, no shadow) from ~98 m, LOD 3 from ~267 m at Epic; / 1.4 at Low
  (`r.StaticMeshLODDistanceScale`), where LOD 0 is not baked (`lyud.Forest.BakeFirstLod 1`). LOD 0 is ~60% of a kind's
  triangles; LOD 1 keeps a sixth of the leaves and the branches to the first order.
- Materials: `M_PlantBark`, `M_PlantLeaf` (two-sided foliage), `M_PlantNeedle` (masked, two-sided, also the cards) all
  have a world position offset: the tree wind (`unreal/scripts/tree_wind.py`), which **fades to zero 40-90 m from the
  camera inside the material** (`fade = 1 - saturate((d - 40 m) / 50 m)`), plus a leaf flutter of a few millimetres.
- Per-instance wind distance (`lyud.Forest.WindDistance` 75 / 70 / 80 / 120 / 0 m x `r.ViewDistanceScale`: 30 / 42 /
  64 / 120 m / unlimited at Cinematic).
- Out of Lumen's scene and the distance fields (`bAffectDynamicIndirectLighting`, `bAffectDistanceFieldLighting` off),
  no collision, lighting channel 1 only. No per-frame render-state updates on the forest's components (checked: only
  a live plant's swap, a level change, the shadow distance's two tiles a frame).

## Suspects, ranked

Estimates are of the forest segment's frame; confidence is how sure the mechanism is real, not the number.

### Epic (70-80 ms)

1. **Geometry: every tree in the frustum, in three or four passes.** ~1000 trees in a 90-degree view out to 500 m at
   ~200 m² a tree; LOD 1 out to ~98 m (~35 trees), cards beyond; no occlusion culling of instances (trunks, the
   upland's hills); each drawn in the depth prepass (masked: pixel shader in the prepass), the base pass and, being WPO,
   the velocity pass. On a tile-based GPU vertex work and binning cost by triangle and by pass, not by pixel, which fits
   sp67's ~0. **25-40 ms, medium-high.** Levers: fewer passes for far trees (fix 1 drops velocity for the still tiles),
   `r.InstanceCulling.OcclusionCull 1` (look-neutral, to measure: `occl1`), cards sooner (fix 3: changes the look, so
   Low only here).
2. **Virtual shadow map never cached for the forest.** Every kind is a WPO primitive; the VSM treats such a primitive
   as moving every frame and draws every page it covers again. If the per-instance wind distance does not stop that
   for non-Nanite instances (not verified in 5.8), the whole forest's shadow (all tiles cast at Epic) is drawn again
   each frame; even if it does, the trees within 120 m sway and dirty the finest clipmap levels round the camera,
   whose pages are then drawn with everything in them. noshadow bounds this at 10-22 ms. **5-15 ms, medium.** Fix 1
   (far tiles: no WPO at all, so cacheable for certain); `coarse0` (non-Nanite out of the coarse pages) to measure.
3. **Velocity pass.** WPO primitives draw velocity every frame: the whole forest in the frustum once more.
   **3-8 ms, medium-low** (depends on 5.8's `r.VelocityOutputPass` / `r.Velocity.EnableVertexDeformation` handling of
   ISM). Fix 1 takes the far tiles out.
4. **Render-thread draw commands.** ~13-20 tiles in reach x up to 12 kinds (3 seeds a species at Epic) x ~10 commands x
   depth / base / velocity / shadow. Dynamic instancing can merge the same kind's commands across tiles (the meshes and
   materials are shared). **2-6 ms of render thread, low** (hidden behind the GPU if the GPU is the bound).
5. Lumen on foliage pixels (screen probes, two-sided foliage): ~5% by nolumen. **~3 ms, medium.** Left.

### Low (27.4 ms)

1. **VSM redraw under the swaying near trees.** Low's wind reaches 30 m; every swaying kind dirties the finest
   clipmap pages round the camera every frame, and those pages are drawn again with every caster in them (LOD 1 trees
   out to ~70 m, the ground). **2-6 ms, medium.** Fix 2 (`lyud.Forest.ShadowRigid 1` at Low).
2. **LOD 1 to ~70 m and its shadows.** LOD 1 trees are the shadow casters (cards cast none) of every tile within 120 m,
   in every direction. **2-5 ms, medium.** Fix 3 (`lyud.Forest.LodDistanceScale 0.75` at Low: cards from ~53 m).
3. **WPO on tiles that cannot move** (the reach at Low is 105 m; 200 m are drawn): velocity and uncacheable shadows of
   the far half of the drawn tiles. **1-3 ms, medium.** Fix 1.
4. Per-primitive work of the forest's ISMs (~7-10 tiles in reach x ~4-8 kinds at 1 seed) and the forest floor's and
   grass's hierarchical components (CPU cluster walk per view; floor shadows are off at Low). **1-2 ms, low.**
   The floor's CPU side is PR #122's.

## Fixes on the branch

- `de4ea1519` **Forests: tiles out of the wind's reach draw without world position offset** (`lyud.Forest.StillTiles`,
  default 1, every level, look-neutral). A tile whose trees' feet are all farther than the wind's reach turns
  `bEvaluateWorldPositionOffset` off on its kinds; reach = the level's wind distance (the larger of it and it x
  `r.ViewDistanceScale`, so it holds whichever way the engine reads it), at most the material's own 90 m fade, + 30 m
  for a crown's height and reach: Low 105 m, Medium 100, High 110, Epic and Cinematic 120. On within the reach, off past
  it + 25% (at least 30 m); shares the shadow distance's check (twice a second / 20 m of camera) and its two tiles a
  frame; a game starts with every tile still and the near ones take the wind in the first frames. Why it is invisible:
  past 90 m the material's wind is zero and the leaf flutter is a few mm (0.1 px at 720p); a tree whose foot is 120 m
  away has no vertex within 90 m. Also: where the level's per-instance distance is unlimited (Cinematic's 0) it becomes
  120 m. Expected: Epic forest **-5..-15 ms** (velocity and VSM of ~80% of the drawn tiles), overlook more; Low
  **-1..-3 ms**. Same commit:
- **`lyud.Forest.ShadowRigid`** (ECVF_Scalability, default 0 = today): the kinds' `ShadowCacheInvalidationBehavior`
  Rigid; the trees keep swaying, their shadows stand still (a page drawn later may show the leaves at another phase:
  a small step in a leaf shadow, at Low's half-resolution hard shadows hardly seen). Applied on a change of level, one
  forest a frame. Expected at Low **-2..-6 ms** (ShadowDepths).
- `2ee0e7f35` **`lyud.Forest.LodDistanceScale`** (ECVF_Scalability, default 1 = today): every baked kind's LOD
  distances x the factor, read when a kind is baked (the next start, a season's rebake). Proposed 0.75 at Low: cards
  (no shadow) from ~53 m instead of ~70, LOD 1 from ~14 m. Expected at Low **-2..-5 ms**; visible: tree shadows end
  nearer and the crowns turn to cards nearer.
- `tools/bench_gfx.sh` variants `still0`, `rigid1`, `coarse0`, `occl1` (docs/benchmark.md).

## Proposed ini lines (Config/DefaultScalability.ini)

```
[ShadowQuality@0]
lyud.Forest.ShadowRigid=1
[ShadowQuality@1]
lyud.Forest.ShadowRigid=0
[ShadowQuality@2]
lyud.Forest.ShadowRigid=0
[ShadowQuality@3]
lyud.Forest.ShadowRigid=0
[ShadowQuality@Cine]
lyud.Forest.ShadowRigid=0

[FoliageQuality@0]
lyud.Forest.LodDistanceScale=0.75
[FoliageQuality@1]
lyud.Forest.LodDistanceScale=1
[FoliageQuality@2]
lyud.Forest.LodDistanceScale=1
[FoliageQuality@3]
lyud.Forest.LodDistanceScale=1
[FoliageQuality@Cine]
lyud.Forest.LodDistanceScale=1
```

`lyud.Forest.StillTiles` is not a level's knob (ECVF_Default, on everywhere). Engine lines worth a bench first
(look-neutral or nearly; check each exists in 5.8 with `help <name>`): `r.InstanceCulling.OcclusionCull=1` at every
level (`occl1`), `r.Shadow.Virtual.NonNanite.IncludeInCoarsePages=0` at Low then Epic (`coarse0`; coarse pages serve
far receivers, volumetric fog and translucency), `r.Shadow.Virtual.Cache.MaxMaterialPositionInvalidationRange=12000`
if 5.8 has it (a global version of fix 1 for every WPO material: anything waving past 120 m, festival flags, would get
a still shadow).

## What confirms each suspect on the Mac

- **GPU or render thread?** `stat unit` with `stat unitgraph`; better an Insights trace (`-trace=cpu,gpu,frame`) of
  the forest segment: a render thread that waits shows long `WaitForGPU` / Metal present waits; a render thread that
  is the bound shows `InitViews`, `GatherDynamicMeshElements`, `SetupMeshPasses` / `MeshDrawCommandPassSetup` long.
  At Low `r.ScreenPercentage 50` vs 30 and `lyud.Forest.ShadowDistance 1`: if neither moves the frame, the CPU is it.
- **Geometry (Epic 1, Low 2):** `stat gpu`: PrePass, BasePass, Velocity, ShadowDepths shares; Xcode Instruments, Metal
  System Trace / GPU counters: vertex vs fragment time per encoder, tiler and parameter-buffer use. Triangles per kind:
  the forest's `DescribeState` ("triangles in all kinds by LOD") or the `TREEBAKE` verbose log line; `occl1`, and
  `lyud.Bench.ForestMinLod 2` against base.
- **VSM (Epic 2, Low 1):** `r.Shadow.Virtual.ShowStats 1` / `stat VirtualShadowMapCache`: pages rendered vs cached a
  frame, standing still in the wood; `r.Shadow.Virtual.Cache.DrawInvalidatingBounds 1` (which primitives invalidate);
  the cached-page visualisation (`viewmode` VSM / `r.Shadow.Virtual.Visualize`). With fix 1 the far tiles must drop
  out of the invalidating set; `still0` / `rigid1` against base in `stat gpu` ShadowDepths.
- **Velocity (Epic 3):** `stat gpu` Velocity (or the depth pass if velocity goes there) with `still0` against base;
  `r.Velocity.EnableVertexDeformation 0` as a bound (TSR ghosts on swaying leaves: test only).
- **Draw commands (Epic 4, Low 4):** `stat scenerendering` (mesh draw commands, instance culling), `stat initviews`
  (processed / culled primitives), `stat instanceculling`; Insights render-thread scopes as above.

## Not done

- The live and lone trees (`AProceduralPlant`'s far tree: the town's maples, the yards) have the same WPO; fix 1 could
  extend to them per plant.
- No change to Epic's LODs or draw distance (they would show). An impostor / octahedral far LOD for LOD 3 (~700 trees
  past 267 m at Epic, wood tubes and cards) would cut the far geometry most; it needs a capture pass and a material.
- Nanite for the baked trees: runtime `BuildFromMeshDescriptions` makes no Nanite data here, and Nanite foliage with
  WPO and masking is its own cost on Metal; not tried.
