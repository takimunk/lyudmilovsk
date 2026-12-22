# Frame-time spikes (p95), 2026-12-22

Branch `perf-1222-spikes` from main 1659d1188. Cloud container, no Unreal: the engine code was read, not run. The headless
sims were run, and one piece of engine-side work (a tree's branch skeleton) was timed offline with the plant model.

**Starting point.** Full world on the Mac at 1080p, main 1659d1188.

| preset | median | p95 |
|---|---|---|
| Epic | 29.6 ms | 68.9 ms |
| Low | 19.5 ms | 30.2 ms |

At Epic the p95 by place is forest 71.4 ms, terrace 35.8 ms and hall 20.9 ms. The full world is game-thread bound.

## What a p95 can be made of

- **p95 means at least 5% of frames.** A 16 s forest walk at ~20 fps is ~320 frames, so its p95 is the 16th-slowest frame.
  The 8 s terrace at ~35 fps is ~280 frames, so its p95 is the 14th-slowest. A hitch once a second or rarer, or one per
  route pass (a hall filling, a sync load, GC every 61 s), only moves p99 and max. To move p95, work has to recur at about
  2 Hz or more (a 0.25 s or 0.5 s beat), or be a sustained cost that affects many frames (a camera walking through a wood).
- **The overall p95 (68.9) is almost the forest's p95 (71.4).** The forest is about a tenth of the route's frames and has
  the slowest ones. So the overall p95 is close to "a typical forest frame", which is the forest's **sustained** cost more
  than spikes. The Mac run should report the forest's **median** next to its p95 (see the last section). If the median is
  60 ms or more, the forest p95 is not a spike problem.
- **The benchmark flies the route once at triple speed before it times anything, and times Epic last.** One-time work
  along the route (nests put on branches, a station hall filled for the first time, first loads) mostly lands in the
  untimed warm-up.
- **A preset change already spreads the forests out.** At each preset change every forest re-applies its graphics level,
  one forest per frame, so their quarter-second beats end up spread across frames. Play without a level change did not get
  this spreading (fix 5).

## Headless numbers (this container, x86, clang -O2)

| what | result |
|---|---|
| `tools/peoplesim/run.sh bench` (990 people, Wed 12:00, 60 s at 60 Hz) | mean 0.053 ms, p95 0.097, p99 0.35, max 1.19 ms a step |
| `tools/birdsim/run.sh bench 16 30 30` (2491 birds, 16:00, hero at the busiest spot, 85 birds within 40 m) | mean 0.064 ms, p95 0.116, p99 0.19, max 0.70 ms a step |
| `tools/animalsim/run.sh bench` (45 animals) | mean 0.002 ms, p99 0.007, max 0.12 ms a step |
| Tree branch skeleton, `FPlantSkeleton::Build` + `Evaluate` (what a bird perch check builds per tree), best of 5 | Scots pine 0.9 ms, Norway spruce 1.7-2.5 ms, silver birch 1.4-4.0 ms, maple 1.4-1.8 ms, aspen 0.3-0.7 ms, rowan 0.1-0.3 ms; 1-9 k segments (80-330 KB) a tree |

The three sims are far below the spikes, and their internals belong to another agent. No change was needed in when the
engine calls them.

## Suspects, ranked by estimated game-thread ms

Cost is instances times work, estimated for an M-series Mac. "Conf." is how sure the estimate is: the code path is
certain, but how often it runs on the route is not measured.

| # | suspect | where | est. cost | conf. | status |
|---|---|---|---|---|---|
| 1 | **Forest floor relayout commits.** Every 6 m of camera travel, every kind (~60) is re-committed, 2 per frame for ~30 frames. Each commit is `ClearInstances` + `AddInstances` of 2-8 k instances, per-instance custom data and a proxy rebuild. The 14 shadow-casting kinds (boulders, logs, stumps, branches, roots, cushions) also drop the virtual shadow map pages under their ~80 m bounds each time, so the forest's shadows are drawn again (GPU). | forest walk (and flight) | 2-6 ms GT on about half the walking frames, plus GPU VSM re-renders | medium | **fixed on perf-1222-floor** (incremental commit, see below) |
| 2 | **Bird perch branch builds.** A wild bird's perch on a tree whose skeleton is not cached built it on the game thread, one tree per frame (`ResetBuildBudget(1)`). The cache is trimmed to 24 trees every 5 s. In a wood with birds coming and going around the camera, this runs on many frames. | forest, terrace (club trees) | 1-4 ms on the frames that build | medium | **fixed** (async) |
| 3 | **New bird bodies in one frame.** A flock settling within 25 m (the door flock of pigeons on the terrace, a flock landing in a wood) made up to 12 `ABirdActor` in one frame. Each is a spawn, a skeletal mesh, an anim instance, clips, and three plumage passes (`SetSpecies` runs twice: from `BeginPlay` again). | terrace, forest | 0.5-1.5 ms a body, up to ~10-15 ms a frame | low-medium (how often flocks land is unknown) | **fixed** (2 a frame) |
| 4 | **Station hall fill.** `ALyudStationHall::SpawnPeople` makes the staff and up to 9 passengers in one frame once the camera is within 35 m. `ANpcBody::Setup` does a **synchronous** `LoadObject<USkeletalMesh>` for any model not yet in memory (no prefetch here, unlike the town, the riders and the yard kids). | Aton hall by the club's door and terrace | 10-50 ms once per approach, 10-100 ms if a model must be read from disk | medium | **not fixed** (needs a prefetch on approach: who is spawned depends on the hall's random draw) |
| 5 | **Forest beat in one frame.** The ~350 forest tiles begin in the same frame and keep one 0.25 s beat, so one frame in every ~8 (at 30 fps) runs all their ticks: bake requests for every kind (~12-24 a tile), camera checks, and the tree walk of a near tile. | everywhere, in play | 1.5-3 ms in a quarter of frames at 30 fps | medium | **fixed** (phase per forest) |
| 6 | **Cable car riders.** A cabin within 90 m made all its riders' bodies in one frame (up to 8, `SpawnActor` + `Setup` + book prop each). | terrace (Aton station) | 1-3 ms a body, up to ~10-20 ms once per full cabin | medium | **fixed** (1 a frame) |
| 7 | **Nest placement.** `FBirdPerches::ForEachBranch` walked every tree in the world (~100 k) for each nest put up (up to 6 every 0.5 s within 160 m). It also builds the skeletons of the trees within 6 m on the game thread, without a budget. | forest, first visit (mostly the untimed warm-up) | 0.3-0.5 ms walk per nest, plus 1-4 ms per new tree | high (code), low (frequency) | **walk fixed** (grid); skeletons left synchronous, cached per tree |
| 8 | **Forest floor `LayCell` strings.** Two `FString`s per kind per cell laid (~60 kinds x up to ~35 cells a frame) while a relayout lays out. | forest walk | 0.3-1 ms on layout frames | medium | **fixed** |
| 9 | **Yard kids.** A yard game coming within 150 m made all its kids' bodies in one frame. | town yards (not on the route) | a few ms per kid | medium | **fixed** (1 a frame) |
| 10 | **People engine beats.** `PickTownBodies` + `ShadeBodies` (0.25 s, ~900 people, a sort), `TrimParked`. | town | 0.2-0.4 ms every 0.25 s | medium | left (people thread's area; small) |
| 11 | **Window lights.** `ULyudWindowLights::UpdateAll` walks every window once a second. | town | ~0.4 ms, 1 Hz | medium | left (1 Hz cannot set a p95) |

### Ruled out (read, and the cost or frequency is too small to matter)

| suspect | why it does not matter |
|---|---|
| Live plant swaps in forests | Only fruit trees are made live (`bLiveOnlyInteractive`, apple is the only `FruitItem`). The upland forest has none. |
| Plant re-shaping (`lyud.Plants.ShapeBudgetMs`) | A re-shape needs a visible age or day change. In real time that is hours apart. |
| Tree bake cache | Bakes run on workers. The game thread only hands jobs off. |
| Soundscape `LoadLazyPool` | Its groups (sailing, ship, Europa, winter, north, Topi, restaurant, fishing) are not on the route, and each loads once. |
| GC | The engine default (61 s) gives one or two frames per run: p99/max, not p95. |
| Sun and moon light `MarkRenderStateDirty` | Only when the cloud tint or shadow owner changes (seconds apart at 16:00). The light turns only every 0.01°. `lyud.Bench.SkyFreeze` gained nothing on 2026-10-21. |
| Bird renderer ISMs | Instances are reused, batched, and never rebuilt per frame. |
| `BirdLife::UpdateBodies` | A class iterator over a few dozen bodies, 4 Hz. |
| Grass patches | 2 s beat, no work in a steady state. |
| Forest shadow tiles | At most 2 tiles change per frame, by design. |
| AnimalSim long paths | Max 0.12 ms a step in the bench. |

## Fixes on this branch

| commit | change | expected effect |
|---|---|---|
| 0b285fa58 | `BirdPerches`: a missing tree skeleton for a wild bird's perch check is built on a worker. At most 2 builds run at once. The species, tree and season are copied, as the tree bake jobs copy them. `FindNear` answers "can't say yet", which the sim already handles: the bird goes, and is checked again near the camera. The result is collected a frame or two later. `lyud.Birds.PerchAsync 0` gives the old behaviour. `ForEachBranch` (nests) now looks only at the 20 m grid cells in reach, in the old order. | forest and terrace: -1 to -4 ms on frames that built a skeleton. Forest p95 maybe -1 to -3 ms. |
| 8ea3179cc | `AProceduralForest`: after its first beat, each forest waits a share of a beat chosen by its name (0.025-0.25 s), then keeps the 0.25 s beat. | play: the 1.5-3 ms beat frame spreads to ~0.3 ms every frame. Bench: little (already spread, see above). |
| e9b22c83d | Bird bodies: at most 2 new per frame (`lyud.Birds.BodiesPerFrame`). The rest are drawn instanced meanwhile, as a body still loading already is. A bird approaching the hand or eating from it is not held back. | terrace: a landing flock costs ~2-3 ms per frame instead of up to ~10-15 ms in one frame. p95/p99 -1 to -5 ms if flocks land during the segment. |
| 31a3001b9 | Cable car riders: 1 new body per frame while the cabin is still ~90 m away. | terrace: removes a 5-20 ms frame per full cabin (p99/max). |
| 99ca14c12 | Yard games: 1 new kid body per frame. | town hitches (not on the route). |
| b2061d025 | Forest floor: a kind's layout name and roots flag are made once. | forest walk: -0.3 to -1 ms on layout frames. |

The look and behaviour stay the same. These things can now arrive a little later:

- a wild bird's perch answer, a frame or two later;
- a new body (bird, rider, kid), a few frames later, while it is far, small, or drawn instanced;
- a forest's second beat, sooner than before.

## Not fixed, and what it would take

1. **Forest floor commits (#1): fixed on `perf-1222-floor`** (stacked on this branch). The commit is now
   incremental (`lyud.ForestFloor.Incremental`, default 1; 0 gives the old full commit for an A/B):
   - Only the pieces that came into or left a kind's ring change. A piece that left frees its instance. A piece that
     came takes a free instance (`UpdateInstanceTransform` + `SetCustomData`, no dirty) or is added on the end. Any free
     instances left over are filled from the end, and the end is removed.
   - A kind with no change sends nothing. No `ClearInstances`, no `MarkRenderStateDirty`.
   - Each piece knows its instance and each instance its piece. Dropped cells and a re-laid near band free their
     instances first. The falling leaves are diffed by a key per leaf.
   - Up to 8 kinds go in a frame while they stay under ~3000 instances touched.
   - The same camera position gives the same instances at the same transforms. Cull distances, density, seeds and
     margins are unchanged. The bigger margin for the wide shadow kinds was not needed: they now touch ~33 instances a
     step instead of re-sending ~600, and no longer recreate their proxy.
   - Headless proof, `tools/forestfloorsim/run.sh` (the real commit functions, copied out unchanged and built against a
     mock HISM), on a 1.2 km walk with 58 kinds: after every commit the instances equal the full layout's, with 0
     mismatches. That holds for ordered and swap removal, for a re-laid near band, and with snow coming and going.

     | instances touched per 6 m step | full (before) | incremental |
     |---|---|---|
     | all kinds | 226k (113k cleared + 113k sent again) | 16k (the rings' edges) |
     | 14 shadow kinds | 597 re-sent, 14 proxies remade | 33, no proxy remade |
     | render states remade | 58 | 0 |

   Mac: `tools/bench_forest.sh floorfull nofloor` (floorfull = `lyud.ForestFloor.Incremental 0`) against base, compared on
   the forest median and p95. In Insights, `AForestFloor::Tick` frames should show no `CreateRenderState` /
   proxy creation for the `Floor*` components. Look for pop-in at the cull edges while running (none expected: same
   rings).
2. **Station hall fill (#4).** Start `ANpcBody::IsModelReady` (a prefetch) for the hall's staff and pool models at about
   twice `PeopleOn`, and make the bodies over a few frames.
3. **ABirdActor double setup.** `SetSpecies` runs at spawn and again in `BeginPlay`, and `ApplyPlumage` runs three times.
   Halving that would halve a body's cost. Left to the birds thread.

## What the Mac bench must check

1. **It builds** (Mac clang `-Werror`, `-Wshadow`). New members: `FBirdPerches::FBuildJob` (`std::atomic`), `Building`,
   `MaxCrownRadius`, `CollectBuilds`, `StartBuild`, `BuildSegs`. New cvars: `lyud.Birds.PerchAsync`,
   `lyud.Birds.BodiesPerFrame`.
2. **Per-segment median and p95 for forest and terrace, before and after.** Is the forest p95 a sustained cost (median
   close to p95) or spikes?
3. **A/B in one process.** `tools/bench_forest.sh base nofloor` plus passes for:
   - `lyud.Birds.PerchAsync 0` vs 1;
   - `lyud.Birds.BodiesPerFrame 12` vs 2;
   - `lyud.ForestFloor.Shadows 0` (the cvar is `lyud.ForestFloor.Shadows`, see `CVarFloorShadows`).
   - `lyud.ForestFloor.Incremental 0` vs 1 (perf-1222-floor: `tools/bench_forest.sh floorfull nofloor`, the old full floor commit against the incremental one).
4. **An Insights trace of the forest and terrace segments** (`EXTRA="-trace=default -tracefile=..."`). Look at the slow
   frames for:
   - `AForestFloor::Tick` / `CommitKind`;
   - `FBirdPerches::FindNear`;
   - `ABirdLifeRenderer::Draw`;
   - `ALyudStationHall::SpawnPeople`;
   - `FlushAsyncLoading`.
5. **Birds still sit on real branches** in a wood and at the club. None should float: `lyud.Birds.PerchAudit 60` prints a
   BIRDPERCH line that should say "in the air 0".
