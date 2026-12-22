# Single long frames (hitches), 2026-12-22, round 5

Branch `perf-1222-r5-hitch` from `perf-1222-r4` (5dec82769). Cloud container, no Unreal: everything here was read, not
run, except the people sim bench across midnight. Not repeated here (see spikes_1222.md, hall_1222.md, plants.md,
r2_tick.md): perch skeletons async, forest beats phased, bird bodies 2/frame, riders and yard kids 1/frame, forest floor
incremental, hall bodies 1/frame, fallen fruit physics, LyudJsonCache, ULyudStartupQueue, ULyudPrefetch. Some of these
are on their own branches and not in this base. This branch touches none of their files.

## Hitches and p95

The Low p95 (27.7 ms against a median of 15.8 ms) is unlikely to come from rare hitches. As spikes_1222.md explains, a
p95 is the 5% slowest frames: at ~60 fps that is 3 frames a second. Work that happens once (a body made, a sync load, a
GC every 61 s) moves only p99 and max. A p95 that far above the median is most likely the slow segments' sustained cost
(forest, terrace, academ), or work on a beat of 0.25 s or less.

The fixes below remove single long frames in play. Their effect on the bench's p95 will be small, and they show in p99,
max and `stat dumphitches`. What the route p95 is made of needs the per-segment median and p95 and an Insights trace (last
section).

## Suspects, ranked

"Est." is the cost of the long frame on an M-series Mac, estimated as instances times cost. "Conf." is how sure the
estimate is.

| # | what | when it fires | est. | conf. | status |
|---|---|---|---|---|---|
| 1 | **A lone tree turning from its bake to its full shape.** `AProceduralPlant::Tick` -> `Apply(.., bSummary=false)`: `Skeleton.Evaluate` (1-4 ms for a grown tree, see the plant model timings in spikes_1222.md), every leaf, bloom and litter ISM refilled with per-instance custom data and `MarkRenderStateDirty`, and the wood mesh (`BuildWood`, "~50 ms for a grown poplar") the first time. `lyud.Plants.ShapeBudgetMs` lets one re-shape a frame start, however long it runs. | Each time the camera comes within `SummaryDistance` (150 m) of a garden, street or club tree. Academgorodok's street has 321 plants. Also the terrace's club trees. | 2-10 ms a crossing, 20-50 ms with the first wood build | medium | **not fixed** (plants area; the shape would need building on a worker, as the bird perch skeletons now are). Confirm: the log already prints `Plant: re-shaping <name> (<species>) took N ms` above 50 ms. |
| 2 | **Cats and dogs spawned all at once.** `AAnimalLifeRenderer::Draw` made a body for every wanted animal without one in the same frame, up to `lyud.Animals.Bodies` (20 at Epic, 8 at Low). Each is `SpawnActorDeferred<AAnimalActor>` plus a skeletal mesh, anim instance, collar, eyes and coat MIDs. | A teleport (also every bench segment start), or a colony or the yard cats coming into reach | 1-2 ms a body, so 8-30 ms a frame | medium | **fixed** ff8da6fe7 |
| 3 | **Town dressing sets made all at once.** `ULyudCityDress::Tick` -> `ApplyTo` makes a set's `UStaticMeshComponent` (NewObject + RegisterComponent) the first time the set shows, in the same frame for every building in town. | The first pass after begin play; rain starting or stopping (the wet umbrellas at every entrance); the 10-minute steps that open shops or start weekly sets; developer mode "all shown" (~1000 sets) | 0.05-0.1 ms a set, so 3-20 ms (100+ ms all shown) | medium | **fixed** 043e9507b |
| 4 | **Rain roof map.** `ALyudRainFx`: after a teleport the 64x64 map is traced 1024 cells a frame (up to 4 traces of 180 m each) for 4 frames. In motion, every 1.5 m roof cell crossed dirties a whole 64-cell row, and that row is traced in the next frame (budget 256). | Teleports and bench segment starts (fill). Walking: about once a second. Flight: most frames. | fill 5-15 ms a frame for 4 frames; a row 0.5-1.5 ms | medium | **not fixed** (weather and visuals thread). A smaller fill budget (512) and spreading a row over 2-4 frames would do it. |
| 5 | **Garbage collection.** `DefaultEngine.ini` has no `gc.*` settings, so a full reachability pass runs every 61 s over a world of tens of thousands of components and transient objects. | every 61 s, and at a level change | 10-40 ms (not measured) | low | **left**. It needs a trace first. Incremental reachability (`gc.AllowIncrementalReachability`) assumes every reference goes through `TObjectPtr`; the code has many raw `UPROPERTY` pointers, so turning it on is not a blind change. |
| 6 | **PSO / shader first use.** Materials and MIDs are created in code at first sight (plants, dressing, festival parts, rain, birds' plumage). If the PSO precache misses a combination (a runtime mesh's vertex factory, an MID's static switch), the first draw compiles on Metal. | the first sight of each kind | 5-100 ms once each | low | **left**. Confirm with the PSO hitch log lines and `r.PSOPrecache.*`. A recorded bundled PSO cache (`r.ShaderPipelineCache.*`) is the fix if they show. |
| 7 | **People life's slow beats in step.** `UPeopleLifeSubsystem::Tick`: ThingHolds and guest flags (1 s), dialogue registration with a `TActorIterator` (2 s), flat lights (2 s), sailing (3 s), memory sync (5 s) and snow slots (5 s). All their timers start at 0, so they coincide every 10 s and all six fire together every 30 s. | every 2 / 10 / 30 s in town | 0.3-1 ms extra on those frames | low | **left** (people thread). Fix: start each timer at its own fraction of its period (e.g. `LightTimer = 0.5f`, `SaveTimer = 1.25f`, `SailTimer = 1.75f`, `SnowTimer = 3.1f`, `DialogueTimer = 0.9f`). |
| 8 | **City lights' passes in step.** `ULyudWindowLights`: the windows pass (1 s, every building's windows) and the lamps pass (0.5 s) began on the first tick and stayed in step. | every second in town | 0.2-0.5 ms | medium | **fixed** ff8da6fe7 (the lamps wait a frame when they coincide) |
| 9 | **World map and binoculars textures.** `ULyudGameScreen::MapTexture` / `BinocularsMask` call `LoadObject` on first use (T_WorldMap is 550 KB). r2_save SL-4, still open. | the first map or binoculars use | 5-20 ms once | high (code) | **left** (UI thread). Fix: `ULyudPrefetch::Ready` on both paths in `OnWorldBeginPlay`. |
| 10 | **Corvid coin mesh.** `ULyudHandOff::TickCoins` calls `LoadObject` on `SM_CorvidItem_Coin` at the first coin handoff. | once | 1-5 ms | high (code) | left (people thread; small) |

### Ruled out

| suspect | why |
|---|---|
| Midnight and day turns | The people sim was benched across midnight (`tools/peoplesim/run.sh bench 2 23.97 120 60`): mean 0.059 ms, max 0.71 ms a step. The other day handlers (sun times, station day plan at 4:00, letters) are small. `UGameCalendar` has no delegates (systems poll), and at `TimeScale` 1 an hour is an hour. |
| Festival start | Decorations are built one per 2 s update (`bBuilt`); shows spawn a handful of actors. |
| Trains, cable cars, station lifts | Built at world start, never spawned in play. |
| Explicit `CollectGarbage` / `FlushAsyncLoading` / `FlushRenderingCommands` | None in Source. |
| `TObjectIterator` | Only in console reports, startup, preset changes, and winter's 2 s pass (already moved to class iterators). |
| Remaining `LoadObject` calls in play | Everything else is in constructors, BeginPlay or Setup, is cached after the first call, or already goes through ULyudPrefetch (bird bodies, nests, NPC PC clips, music records, animal breeds, sit sequence). Winter's 1.8 MB read is on its worker (r2 SL-3, done). |
| Grass patches | A season change is three scalar parameters. Herb rebuilds near the player run one a frame. |
| Nest renderer | Moves in place when the count is the same; meshes are prefetched. |

## Fixes on this branch

| commit | change | expected effect |
|---|---|---|
| 043e9507b | `ULyudCityDress`: at most `lyud.City.Dress.NewPerFrame` (default 4, `ECVF_Default`, 0 = no limit as before) new set components a frame. A pass that runs out stops at that building and goes on from it the next frame (`ResumeAt`). If the moment changes, something marks the subsystem dirty, or a building goes away, the pass starts over from the first building. Hide and show of existing sets are unchanged. | rain start, shop hours, the first pass: a 3-20 ms frame becomes ~0.3 ms a frame over a few dozen frames. Sets that show for the first time can appear up to ~0.5 s later. They are props without collision, drawn at most 16-80 m away. |
| ff8da6fe7 | `AAnimalLifeRenderer::Draw`: at most `lyud.Animals.NewBodiesPerFrame` (default 2, 0 = no limit as before) new `AAnimalActor` spawns a frame, nearest first. The others are skipped for that frame, as an animal whose breed folder is still loading already is: no body and not drawn. A spare body handed out again is not counted. `ULyudWindowLights::Tick`: the lamps pass waits a frame when it would run in the frame of the windows pass. | teleports and colonies: a 8-30 ms frame becomes 2-4 ms frames over 4-10 frames. The far animals of a group appear a few frames later. Town: 0.2-0.5 ms off one frame a second. |

Gameplay does not change. The animal sim runs without bodies: a body is only drawn and driven from it. The code that reads
a body (name tags, friends, pets, the hero's dog, `UAnimalLifeSubsystem::BodyOf`) already checks for none, as it must
while a breed is loading. Dressing sets have no collision.

## What the Mac run must check

1. **Build** (`-Werror -Wshadow`). New: `CVarCityDressNewPerFrame`, `ULyudCityDress::ResumeAt`, and the extra
   `ApplyTo(.., int32& NewLeft, bool& bOutOfNew)` arguments (anonymous namespace in `LyudCityDress.cpp`);
   `CVarAnimalsNewBodiesPerFrame` and the locals `NewCap` / `NewMade` in `AAnimalLifeRenderer::Draw`; the local `bAllNow`
   in `ULyudWindowLights::Tick`. `tools/check_unity_names.py`: 0 duplicated names.
2. **A hitch capture.** `-trace=cpu,frame,loadtime,object,gpu -statnamedevents` (with `bench.sh`: `EXTRA="-trace=... -tracefile=..."`).
   In the console, `t.HitchFrameTimeThreshold 25` (the cvar's name in 5.x; the task's `t.HitchThreshold` may be meant)
   and `stat dumphitches`, so every frame over 25 ms logs its stat stack. In Insights, sort the frames by length and look
   at the top 20 for:
   - `AProceduralPlant` Tick / `Apply` (suspect 1), next to the log's `Plant: re-shaping ... took` lines;
   - `AAnimalLifeRenderer` Tick and `AAnimalActor` BeginPlay (2). A/B: `lyud.Animals.NewBodiesPerFrame 0` vs 2, with a
     teleport into a yard with cats (`Dev` teleport points);
   - `ULyudCityDress` Tick (3). A/B: `lyud.City.Dress.NewPerFrame 0` vs 4, with `lyud.City.Dress 2` then 1, and
     `lyud.Weather.*` rain on and off;
   - `ALyudRainFx` Tick and `LyudRainRoof` trace counts (`stat collision`) on the flight segment and after a teleport (4);
   - `CollectGarbage` / `IncrementalPurgeGarbage` and the `LogGarbage` line "GC took N ms" (5);
   - `FlushAsyncLoading`, `LoadObject` / `LoadPackage` on the game thread (`loadtime` channel), anything in play (9, 10);
   - PSO: the `LogRHI` / `PSO creation hitch` lines and `r.PSOPrecache.Validation 2` + `stat PSOPrecache` (6).
3. **Per-segment median and p95 at Low**, so the p95 can be split into sustained segment cost and hitches.
4. **Look:** a cat yard after a teleport shows its cats within a few frames. Rain on: the umbrellas appear at the
   entrances within about a second. `lyud.City.Dress.Report` gives the same counts as before once settled.
