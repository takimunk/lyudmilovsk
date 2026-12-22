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
| 1 | **A lone tree turning from its bake to its full shape.** `AProceduralPlant::Tick` -> `Apply(.., bSummary=false)`: `Skeleton.Evaluate` (1-4 ms for a grown tree, see the plant model timings in spikes_1222.md), every leaf, bloom and litter ISM refilled with per-instance custom data and `MarkRenderStateDirty`, and the wood mesh (`BuildWood`, "~50 ms for a grown poplar") the first time. `lyud.Plants.ShapeBudgetMs` lets one re-shape a frame start, however long it runs. | Each time the camera comes within `SummaryDistance` (150 m) of a garden, street or club tree. Academgorodok's street has 321 plants. Also the terrace's club trees. | 2-10 ms a crossing, 20-50 ms with the first wood build | medium | **fixed** 4f7825b92 (r5b: skeleton and wood data on a worker, `lyud.Plants.AsyncShape`). Confirm: the log prints `Plant: re-shaping <name> (<species>) took N ms on the game thread (M ms on a worker before ...)` above 50 ms. |
| 2 | **Cats and dogs spawned all at once.** `AAnimalLifeRenderer::Draw` made a body for every wanted animal without one in the same frame, up to `lyud.Animals.Bodies` (20 at Epic, 8 at Low). Each is `SpawnActorDeferred<AAnimalActor>` plus a skeletal mesh, anim instance, collar, eyes and coat MIDs. | A teleport (also every bench segment start), or a colony or the yard cats coming into reach | 1-2 ms a body, so 8-30 ms a frame | medium | **fixed** ff8da6fe7 |
| 3 | **Town dressing sets made all at once.** `ULyudCityDress::Tick` -> `ApplyTo` makes a set's `UStaticMeshComponent` (NewObject + RegisterComponent) the first time the set shows, in the same frame for every building in town. | The first pass after begin play; rain starting or stopping (the wet umbrellas at every entrance); the 10-minute steps that open shops or start weekly sets; developer mode "all shown" (~1000 sets) | 0.05-0.1 ms a set, so 3-20 ms (100+ ms all shown) | medium | **fixed** 043e9507b |
| 4 | **Rain roof map.** `ALyudRainFx`: after a teleport the 64x64 map is traced 1024 cells a frame (up to 4 traces of 180 m each) for 4 frames. In motion, every 1.5 m roof cell crossed dirties a whole 64-cell row, and that row is traced in the next frame (budget 256). | Teleports and bench segment starts (fill). Walking: about once a second. Flight: most frames. | fill 5-15 ms a frame for 4 frames; a row 0.5-1.5 ms | medium | **fixed** 0b861c463 (r5b: `lyud.Rain.RoofTracesPerFrame` 256, `lyud.Rain.RoofRowFrames` 4) |
| 5 | **Garbage collection.** `DefaultEngine.ini` has no `gc.*` settings, so a full reachability pass runs every 61 s over a world of tens of thousands of components and transient objects. | every 61 s, and at a level change | 10-40 ms (not measured) | low | **left, A/B by console only** (r5b): see "Garbage collection: incremental reachability" below. No `gc.*` line was added to `DefaultEngine.ini`. |
| 6 | **PSO / shader first use.** Materials and MIDs are created in code at first sight (plants, dressing, festival parts, rain, birds' plumage). If the PSO precache misses a combination (a runtime mesh's vertex factory, an MID's static switch), the first draw compiles on Metal. | the first sight of each kind | 5-100 ms once each | low | **left**. Confirm with the PSO hitch log lines and `r.PSOPrecache.*`. A recorded bundled PSO cache (`r.ShaderPipelineCache.*`) is the fix if they show. |
| 7 | **People life's slow beats in step.** `UPeopleLifeSubsystem::Tick`: ThingHolds and guest flags (1 s), dialogue registration with a `TActorIterator` (2 s), flat lights (2 s), sailing (3 s), memory sync (5 s) and snow slots (5 s). All their timers start at 0, so they coincide every 10 s and all six fire together every 30 s. | every 2 / 10 / 30 s in town | 0.3-1 ms extra on those frames | low | **fixed** 90750eb03 (r5b: `LightTimer = 0.5f`, `SaveTimer = 1.25f`, `SailTimer = 1.75f`, `SnowTimer = 3.1f`, `DialogueTimer = 0.9f`; UE subsystem only, the std:: sim is not touched) |
| 8 | **City lights' passes in step.** `ULyudWindowLights`: the windows pass (1 s, every building's windows) and the lamps pass (0.5 s) began on the first tick and stayed in step. | every second in town | 0.2-0.5 ms | medium | **fixed** ff8da6fe7 (the lamps wait a frame when they coincide) |
| 9 | **World map and binoculars textures.** `ULyudGameScreen::MapTexture` / `BinocularsMask` call `LoadObject` on first use (T_WorldMap is 550 KB). r2_save SL-4, still open. | the first map or binoculars use | 5-20 ms once | high (code) | **fixed** 97a399acf (r5b). T_WorldMap was already in `OnWorldBeginPlay`'s prefetch list; T_Binoculars was not and is now. ULyudPrefetch holds both, the `LoadObject` in the getters only finds them (and still loads if asked before the load lands). |
| 9b | **Darkroom tray print** (PR #154 only). `ULyudPhoto::StartDarkroom` decoded a 720x480 JPEG with `FImageUtils::ImportFileAsTexture2D` on the game thread. | opening the darkroom | 2-5 ms once each time | high (code) | **fixed** 74ae3a4c9 on `perf-1222-r5-pr154` (from `interact-1222-arcB`): `lyud.Photo.AsyncTray` |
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

### Round 5b (`perf-1222-r5b`, on top of this branch; and `perf-1222-r5-pr154` for PR #154)

| commit | change | expected effect |
|---|---|---|
| 4f7825b92 | `AProceduralPlant`: a full-detail re-shape from `Tick` (a lone tree turning from its bake to its full shape within `SummaryDistance`, a day step, a wood rebuild) launches a `UE::Tasks` job with owned copies: the skeleton (now a `TSharedRef<FPlantSkeleton, ThreadSafe>`, never rebuilt in place: a new species or seed makes a new object), the season and the previous season, the bark, age, day, seed. The worker runs `Skeleton->Evaluate` and `PlantMeshes::PrepareWood` (the vertices, mark-mask pixels and `FMeshDescription`, split out of `BuildWoodImpl` with the same code). The plant ticks every frame while it waits and keeps showing what it showed. When the job is done and `lyud.Plants.ShapeBudgetMs` allows, `Apply(.., Ready)` shows it (ISMs, MIDs, `FinishWood`: `BuildFromMeshDescriptions` and the mask texture). A job outdated by another `Apply`, a new skeleton, or a tree gone back beyond its bake's distance while still showing the bake is dropped and decided again. `lyud.Plants.AsyncShape 0` gives the old path. | Each tree approached: 2-10 ms (20-50 ms with the first wood) on the game thread becomes roughly the ISM refill plus `BuildFromMeshDescriptions` (an estimated 1-3 ms, 5-15 ms with the first grown wood). The full shape shows 1-3 frames later (the worker's 2-50 ms). The shape itself is the same. |
| 0b861c463 | `ALyudRainFx::UpdateRoofMap`: a fresh map is traced `lyud.Rain.RoofTracesPerFrame` (256; 0 = 1024 as before) cells a frame. A new edge row is traced over `lyud.Rain.RoofRowFrames` (4; 1 = as before) frames, at least 1/4 of the dirty cells a frame, and those traces take the slow refresh's place in that frame. Untraced cells stay `NoRoof` and are skipped by `RoofHeightAt` and the open-sky count, as before. | Teleport: 4 frames of 5-15 ms become 16 frames of ~1.5-4 ms. The rain and wet decal appear ~0.25 s after the jump instead of ~0.07 s (still hidden until the map is whole). Walking: the row spike (64 traces on top of 64 refresh) is gone and the trace count per frame stays level. |
| 90750eb03 | `UPeopleLifeSubsystem`: the slow timers start at their own phase (dialogue 0.9 s, lights 0.5 s, sail 1.75 s, save 1.25 s, snow 3.1 s, thing hold 0). | No frame with all six. Each first fire after the world starts is later, by less than one period. |
| 97a399acf | `ULyudGameScreen::OnWorldBeginPlay`: `/Game/UI/T_Binoculars` joins the prefetch list (T_WorldMap was already in it). | First look through the binoculars: no sync package read. |
| 74ae3a4c9 (`perf-1222-r5-pr154`) | `ULyudPhoto::StartDarkroom`: a worker reads the tray JPEG and decodes it with `IImageWrapperModule::DecompressImage`. A game-thread `AsyncTask` makes the texture with `FImageUtils::CreateTexture2DFromImage`, the same two steps `ImportFileAsTexture2D` runs. A load that lands after the darkroom ended or reopened (`TrayLoad`) or after the subsystem went (weak pointer) is dropped. `lyud.Photo.AsyncTray 0` gives the old path. | 2-5 ms off the frame the darkroom opens. The print shows in the tray a few frames later. |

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
   r5b build risks to look at: `PlantMeshes::FWoodPrep` is forward-declared in `PlantMeshes.h` and defined in
   `PlantMeshes.cpp` as `struct PlantMeshes::FWoodPrep`. `FPlantShapeJob` is forward-declared in `ProceduralPlant.h`
   and held there in a `TSharedPtr` (an incomplete type, fine for `TSharedPtr`). The UCLASS member
   `TSharedRef<FPlantSkeleton, ESPMode::ThreadSafe> Skeleton = MakeShared<..>()` is a default member initializer.
   `#include <atomic>` / `std::atomic<bool>` are in `ProceduralPlant.cpp`. The new free functions in `PlantMeshes.cpp`
   are `PlantMeshesDescribe`, `PlantMeshesFromDescription`, `PlantMeshesWoodData` and `PlantMeshesWoodMask`, plus the
   constant `PlantMeshesWoodMaskSize`. The new cvars are `CVarPlantAsyncShape`, `CVarRoofTracesPerFrame`,
   `CVarRoofRowFrames` and (pr154) `CVarPhotoAsyncTray`. In pr154, `IImageWrapperModule::DecompressImage(const void*,
   int64, FImage&)` and `FImageUtils::CreateTexture2DFromImage(const FImageView&)` need `ImageCore.h`, `Async/Async.h`
   and `Tasks/Task.h`; both modules are already in `Build.cs`. `tools/check_unity_names.py` reports 0 on both branches.
   Look checks: walk up to a lone street tree (Academgorodok) with `lyud.Plants.AsyncShape 1` and then 0. The full
   tree must look the same and show within a few frames. Rain on, teleport: no rain indoors, and the rain appears
   ~0.25 s after the jump.
3. **Per-segment median and p95 at Low**, so the p95 can be split into sustained segment cost and hitches.
4. **Look:** a cat yard after a teleport shows its cats within a few frames. Rain on: the umbrellas appear at the
   entrances within about a second. `lyud.City.Dress.Report` gives the same counts as before once settled.

## Garbage collection: incremental reachability (r5b research, not enabled)

**Verdict: worth a Mac A/B from the console. Do not ship it in `DefaultEngine.ini`.** Epic's page
("Incremental Garbage Collection", dev.epicgames.com) marks the feature **Experimental** and says to use caution
when shipping with it. It says reachability is "not fully thread safe", recommends it for single-threaded builds such as
dedicated servers, and says the analysis can still overrun its time limit. Its one hard requirement for game code is
that every `UPROPERTY` object reference be a `TObjectPtr`: the write barrier that lets reachability run across frames
works through `TObjectPtr`. A raw `UObject*` `UPROPERTY` assigned while a pass is in flight can have its target
reclaimed too early. There are open forum reports of crashes with incremental gather and of streamed `UWorld`s never
freed with incremental reachability on. A client game on Metal with worker threads is outside what the page recommends.

**This project's code (scanned on `perf-1222-r5b`, `Source/Lyudmilovsk`):**

- `UPROPERTY` raw `UObject*` members, including in containers and in `USTRUCT`s: **none found** (grep for a raw `U*`/`A*`
  pointer on the `UPROPERTY` line or the next one). There are 1084 `TObjectPtr` uses, so the conversion was done.
- `AddReferencedObjects`: one, `FLyudBodyAnimProxy` (an anim proxy). It reports `Cur.Seq` / `Prev.Seq`, which are
  `TObjectPtr<UAnimSequence>`. That is fine, but the proxy runs on animation worker threads, the exact case the page
  says is not fully thread safe. Watch the A/B for crashes in anim.
- `FGCObject`: none.
- Non-reflected raw pointers hold objects that are kept alive elsewhere: `ABirdLifeRenderer::BodyClass` (UClass),
  `LyudBite` meshes and material, `BirdAnimInstance` `FoldSeq`/`TuckSeq`, `LyudSoundscape` `Limit`, and
  `ALyudRowBoat::Paints` (`TMap<FLinearColor, UMaterialInstanceDynamic*>`, its MIDs also in the `UPROPERTY Mids`). The GC
  cannot see these in either mode, so they are no new risk. A wrong one would already fail under the full GC.
- `TWeakObjectPtr` (569 uses) and `AddToRoot` (27) are fine in both modes.
- Off-thread code (worker jobs: winter, people load, books, tree bakes, plant shape jobs, darkroom decode) touches no
  `UPROPERTY`. Results come back to the game thread and are assigned there.

**Mac A/B (console, one session each, same route; compare `LogGarbage` "GC took" lines and the frame graph's 61 s
spikes):**

```
gc.AllowIncrementalReachability 1
gc.AllowIncrementalGather 1
gc.IncrementalReachabilityTimeLimit 0.002
gc.TimeBetweenPurgingPendingKillObjects 61
gc.VerifyNoUnreachableObjects 1      (first runs only: checks after each pass that nothing reachable points at a freed object; slow)
```

Off again: `gc.AllowIncrementalReachability 0` and `gc.AllowIncrementalGather 0`. Other knobs worth a look without the
incremental mode: `gc.TimeBetweenPurgingPendingKillObjects` (61 s now, the engine default). It is only the interval:
longer means rarer but bigger passes. `gc.MaxObjectsNotConsideredByGC` / `gc.SizeOfPermanentObjectPool` keep the
startup objects out of every pass (they are cooked-build settings). `gc.IncrementalBeginDestroyEnabled 1` is the
default purge spread. Also `gc.NumRetriesBeforeForcingGC` and `gc.LowMemory.*`. If the A/B is clean
(`gc.VerifyNoUnreachableObjects` silent, no crash over a full bench and a save/load) and the 61 s spike drops from
10-40 ms to ~2 ms slices, an `[ConsoleVariables]` entry can follow later on its own branch.

Sources: https://dev.epicgames.com/documentation/en-us/unreal-engine/incremental-garbage-collection-in-unreal-engine ;
https://forums.unrealengine.com/t/crash-in-garbage-colleciton-with-incrementalgather-enabled/2707623 ;
https://forums.unrealengine.com/t/gc-with-incremental-reachability-never-destroying-uworld-objects-from-world-partition-streaming/2661346

## Incremental GC audit

Branch `perf-1222-gc-audit`, from `perf-1222-hitch-main` (f3f40fca9 sets `gc.AllowIncrementalReachability=1`,
`gc.AllowIncrementalGather=1`, `gc.IncrementalReachabilityTimeLimit=0.002` in `DefaultEngine.ini`). Read, not run: no
Unreal in the container, and the engine source (EpicGames/UnrealEngine, private) could not be reached from it.

**Verdict: DROP f3f40fca9** (revert it, or keep the block out of `DefaultEngine.ini` and A/B it from the console as the
section above says). Our code is clean, and the one conversion below makes it cleaner. The engine is the problem, and the
risk is a rare crash, not a wrong frame:

- Epic's page says incremental reachability is "not fully thread safe": "an object that is being manipulated on a worker
  thread will not be marked as reachable". It recommends it "in single-threaded builds only (for example, dedicated
  servers)". This game is a client with parallel animation, async loading (`LoadPackageAsync`, `FStreamableManager`
  for the soundscape and the prefetch), audio and Niagara threads. Most of that is engine code we cannot audit or fix.
- Epic staff on the forums: the flag `GIsIncrementalReachabilityPending` is not guarded against races, so a worker can read
  a stale value and skip the barrier (Robert Manuszewski). The feature is "experimental and not supported", only used
  internally for single-threaded servers (Johan Torp). It "was only validated in a single server target", with "no plan
  to bring it to a usable state in a regular game target" (Martin Sevigny). That thread is a game with crashes about 5 s
  after a menu-to-level change, gone with the feature off. We change levels the same way (`OpenLevel` on loading a save).
- UE-220719 (levels stuck loading with incremental GC, packaged builds) is backlogged, target 6.0.
- A short Mac run proves nothing here: the race needs a worker's store to land inside a 2 ms slice of a pass.

**What the engine requires of game code (Epic's page, the object-pointer page, UE-386406):** every `UPROPERTY` object
reference must be a `TObjectPtr`. Its store is the write barrier: inline, it checks `GIsIncrementalReachabilityPending`
and calls `UE::GC::MarkAsReachable`. In 5.8 `UE_OBJECT_PTR_GC_BARRIER` is hard-wired to 1, so the barrier is compiled into
game builds (UE-386406 compiles it out in 5.9 unless asked for). The same barrier covers `TSubclassOf`. Epic says the
engine's own `AddReferencedObjects` and `FGCObject` paths already use `TObjectPtr`. The page says nothing on
memcpy/relocation, objects made during a pass, `AddToRoot` or weak pointers. UE-220719 shows that looking up an object
in memory during a pass marks it reachable (level streaming's request of a dead package kept it alive).

**Our code (`unreal/Lyudmilovsk/Source`, the only module; there is no `Plugins` folder):**

| category | count | finding |
|---|---|---|
| `UPROPERTY` declarations (comments stripped, parsed up to the `;`) | 2415 | **0** with a raw pointer in the type, containers and `USTRUCT` members included. 1095 `TObjectPtr` uses. `TSubclassOf` (5) holds a `TObjectPtr<UClass>`. |
| `AddReferencedObjects` / `FReferenceCollector` | 1 | `FLyudBodyAnimProxy::AddReferencedObjects` (`LyudBodyAnim.cpp:462`) reports `Cur.Seq` / `Prev.Seq`, `TObjectPtr<UAnimSequence>` (`LyudBodyAnim.h:22`). The GC calls it through the anim instance's own ARO, not from the animation workers. Every store to `Cur`/`Prev` is in `PlayClip` (`LyudBodyAnim.cpp:753-799`) on the game thread (`GetProxyOnGameThread`). The workers' `Update`/`Evaluate` only read. Safe. |
| `FGCObject`, `TStrongObjectPtr` | 0 | |
| Non-reflected `TObjectPtr` in anim proxies | 3 proxies | `FHeroAnimProxy` (`HeroAnimInstance.h:61-67`) copies from the instance's `UPROPERTY`s in `PreUpdate` (game thread). `FBirdAnimProxy::FoldSeq/TuckSeq` (`BirdAnimInstance.h:119-120`, raw) copy the instance's `UPROPERTY` `FoldSeq` (`:174`) in `PreUpdate`. The instance keeps the clip alive in both modes. |
| Non-reflected raw pointers held across frames | ~70 members | Each is backed by a reflected `TObjectPtr` holder whose store comes first (`BirdLife.h:367/370` by `SoundRefs`, `LyudFishing.h:215-216` and `LyudRowBoat.h:68` by `Mids`, `FLyudMeal` by `ALyudBite::MealAssets`, the dinghy's components by the actor), or is a compare-only scratch set (`LyudDoor.h:454`, `LyudCityBuilding.h:197`, `PeopleLife.h:515`), or is rooted. The GC cannot see a raw pointer in either mode. The only new incremental hazard is a reference moved, without a barrier, from a holder not yet scanned to one already scanned. A raw-only pointer cannot do that: it was never a GC path. |
| `AddToRoot` | 27 | Objects made with `NewObject` and rooted (meshes, MIDs, textures) are new. Those found by `LoadObject`/`FindObject` and rooted through a raw static may exist before the pass and not be reached yet. Five of those caches, and the two diary textures that are unrooted and rooted again, now store a `TObjectPtr` (below). `LyudTerrain.cpp:50/83` and `LyudWidgetComponent.cpp:26` hold the object in a `TWeakObjectPtr`. They rely on the lookup marking it (see UE-220719). |
| memcpy / Memmove / reinterpret casts | 51 | None touch an object reference. They are pixels, floats, headers, `FMemory::Memzero` of `ProcessEvent` parameter frames on the stack, and the wave upload buffer. No `BulkSerialize`. Bitwise moves inside `TArray` reallocation are not stores to new holders, so no barrier is needed. |
| Worker jobs (`UE::Tasks`, `Async`, `ParallelFor`) | 23 sites | No `UObject` is created, assigned or stored. The plant shape job (`ProceduralPlant.cpp:1811`, from 542abc1ad) works on `FPlantSkeleton`, `FPlantBark` (plain floats and enums) and `FMeshDescription`. The meshes and the scar mask are made in `FinishShapeJob` -> `FinishWood` on the game thread. The tree-bake, perch, people-sim, lip-sync, text-table, city, book, topography, winter and polar jobs are data only. The winter `ParallelFor` traces (`LyudWinter.cpp:649/663`) are read-only scene queries. |
| Static / global containers of objects | 9 | LyudPrimitive, GoodsItem, YardGames, DinghyBuild, DinghyCrew: all rooted. Plant caches: weak, rooted. |

**Conversion commit e5fe47df5:** `LyudPrimitive.h` `BasicShapeMaterial`'s static, `LyudDinghyBuild.cpp` `AssetAt` /
`MaterialAt` caches, `LyudDinghyCrew.cpp` `DinghySeatedStandIn` and `LyudSailKit::Clip`, and `BirdBook.cpp`
`FBirdDrawing::Tex` / `AnimalFriends.cpp` `FFriendPortrait::Tex` now hold a `TObjectPtr` instead of a raw pointer. The
diary's drawings are the one real round trip: unrooted when the diary is put away, then found again by `LoadObject` and
rooted on the next open, possibly mid-pass. The store into the `TObjectPtr` is the barrier, so nothing depends on
`AddToRoot` marking it reachable. `FSlateBrush::SetResourceObject` stores into a `TObjectPtr` too. Each static
`TObjectPtr` has a trivial destructor, so the exit-order problem of a static `TStrongObjectPtr` does not apply.

**Residual risk if someone turns it on anyway:** engine worker-thread stores (the documented race); level changes;
async-loaded objects; `LyudDiaryStyle.cpp` `Keep()` roots a `LoadObject` result through a raw pointer (fonts and
textures loaded once at the diary's first open, which also go into a `TObjectPtr` in Slate brushes). Before any
re-enable: run `gc.VerifyNoUnreachableObjects 1` and `gc.ContinuousIncrementalGC 1` over a full bench, with saves and
loads, on Mac and Windows.

Sources: https://dev.epicgames.com/documentation/en-us/unreal-engine/incremental-garbage-collection-in-unreal-engine ;
https://dev.epicgames.com/documentation/unreal-engine/object-pointers-in-unreal-engine ;
https://issues.unrealengine.com/issue/UE-386406 ;
https://forums.unrealengine.com/t/regarding-tobjectptr-performance-regression/2743135 ;
https://issues.unrealengine.com/issue/UE-220719 ;
https://forums.unrealengine.com/t/gc-with-incremental-reachability-never-destroying-uworld-objects-from-world-partition-streaming/2661346 ;
https://forums.unrealengine.com/t/crash-in-garbage-colleciton-with-incrementalgather-enabled/2707623 ;
https://forums.unrealengine.com/t/enabling-allowincrementalreachability-causes-freezes-in-levelstreaming/2706959 ;
https://forums.unrealengine.com/t/knowledge-base-garbage-collector-internals/501800
