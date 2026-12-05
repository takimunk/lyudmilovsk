# Startup time: what the game does before the first playable frame

State on 2026-12-04. This is a reading of the code, not a measurement. Nobody has profiled a start yet, and no
cooked build exists. `file:line` is relative to `unreal/Lyudmilovsk/Source/Lyudmilovsk/Private`. Measure before
fixing: `-trace=default,loadtime` plus Unreal Insights, or the `... built in N ms` lines the builders already log.

## The path

1. The engine starts. `Lyudmilovsk.cpp` is the default game module: no work of its own. Engine subsystems load. The
   game has no GameInstance class (`GameInstanceClass=/Script/Engine.GameInstance`), and the game mode is a Blueprint.
2. `Lvl_Scene01` loads. The map itself refers to little; nearly everything in the town is built in C++.
3. `UWorld::BeginPlay`: about 85 world subsystems run `OnWorldBeginPlay`, then every actor runs `BeginPlay`, all in
   one frame. The window shows nothing new until this frame ends.
4. In a game build (not the editor's Play) `ULyudGameMenuSubsystem::OnWorldBeginPlay` opens the main menu over the
   paused world (`LyudGameMenu.cpp:90-95`).
5. The player presses Continue or Load and `ULyudSaveSubsystem::LoadSlot` calls `OpenLevel` on the same map
   (`LyudSave.cpp:187-198`). Steps 2-3 run again. New game from the start menu only closes the menu.
6. Simulations start a few ticks later, after their `StartDelay`: people (`People/PeopleLife.cpp:1378-1386`), birds,
   animals.

## Top suspects, biggest first

| # | What | Where | Proposed fix |
|---|---|---|---|
| 1 | **A returning player waits for the whole world twice.** The world is built behind the start menu, and Continue or Load opens the same map again. Everything in 2-3 is torn down and built a second time. | `LyudGameMenu.cpp:90-95`, `GameMenu/SLyudGameMenu.cpp:185`, `LyudSave.cpp:187-198` (also `NewGame` `:201-212` from the pause menu) | Show the start menu on a light front-end map (an empty level with the menu and a backdrop) and open `Lvl_Scene01` once, after the choice, with the save pending. The alternative is to apply a save in place when the world has not run yet, but every system's restore path assumes a fresh world (docs/perfhunt/r2_save.md), so that is not safe without that audit. |
| 2 | **Every procedural builder runs in the first `BeginPlay` frame.** Grass patches scatter up to 400k tufts, with a line trace per ground cell and a `TActorIterator` ignore list per patch. Forests lay out their trees with a trace per tree. The public spaces, railway track, city windows and other builders also run there. One frame of many seconds. | `Plants/ProceduralGrass.cpp:580-587` -> `Scatter` `:338`, traces `:380-401`, `MaxTufts` `:418`; `Plants/ProceduralForest.cpp:321-325` -> `Scatter`, trace `:274`; `City/LyudPublicSpaces.cpp:1157`, `Build` `:158` (log `:639`); `Railway/LyudRailTrack.cpp:121`; `World/LyudCityWindows.cpp:391-404` | Spread the start over frames behind a loading screen: a queue of builders a frame, nearest to the player first, with the menu or a loading screen up until the queue is empty. Grass: trace against `ECC_WorldStatic` object types instead of the ignore list (docs/perfhunt/plants.md PL-16), and `Reserve` the instance arrays. The bakes are already on workers (`Plants/TreeBakeCache.cpp:64-70`). |
| 3 | **`City/city_plan.json` (0.95 MB) is parsed into a JSON DOM four times on the game thread.** | `World/LyudCityWindows.cpp:71`, `Festival/LyudFestivalTown.cpp:127`, `Fishing/FishingPlaces.cpp:38`, `Festival/LyudFestival.cpp:348` (that one caches for itself only, `:1603`) | **Done (641a67d3):** `LyudJsonCache::Get(TEXT("City/city_plan.json"))` (`World/LyudJsonCache.h`), one parse a run shared by all of them and the dev panel. See "Changed here". |
| 4 | **The people's data (~3.9 MB of JSON) is read and parsed on the game thread** when the life starts. That is the first seconds of play, a hitch rather than load time: `town_places.json` 2.0 MB, `townsfolk.json` 0.76, `people_places.json` 0.50, `ship_places.json` 0.32, `town_plan.json` 0.38. | `People/PeopleLife.cpp:215-224` -> `People/PeopleSim.cpp:143-174` | Parse on a worker (`UE::Tasks::Launch`) and hand the finished `FWorld` to the game thread, as `City/LyudCityThings.cpp:69` already does for `interiors.json` (1.9 MB). The sim is plain C++ with no UObjects, so this is a contained change. It also needs packaging fix F2 (`std::ifstream` -> `FFileHelper`, docs/packaging.md). Each file is parsed once (see "Changed here"), so there is nothing to share; not moved to a worker yet. |
| 5 | **The localization tables** are parsed on the first `LyudText::Get`: `strings_ru.json` plus every subfolder table (`city` 2.3 MB, `quests` 0.37, `barks` 0.29 ...), about 3.5 MB for Russian. In English or Japanese, the first key missing from that language's table loads all of Russian too, as the fallback, so about 7 MB. There is also a directory listing. Then there is the lip-sync table (0.55-0.63 MB) at the first spoken line. | `LyudText.cpp:79-108`, `:201-204`; `People/LyudBodyAnim.cpp:65-80` | Keep `tools/check_localization.py` at zero missing keys so the fallback table is never loaded. Later, bake the tables to a binary `.bin` with `tools/check_localization.py`. Parse lip-sync on a worker at world start. |

Smaller, worth a look when profiling:

- Synchronous loads in `BeginPlay` (each one flushes async loading in a cooked build when the asset is not already in
  memory): `Weather/LyudRainFog.cpp:257` (4), `Topi/LyudTopi.cpp:274` (4, plus a JSON file), `Winter/LyudWinter.cpp:256`
  (4), `Europa/LyudEuropa.cpp:772` (3), `Sky/LyudRareSky.cpp:120` (2), `South/LyudLighthouse.cpp:308`,
  `Diner/LyudDiner.cpp:491`, `Cruise/LyudMotorShip.cpp:37` (2 each). Move them to `ULyudPrefetch` (`World/LyudPrefetch.h`)
  or `FStreamableManager::RequestAsyncLoad`, as `People/PeopleLife.cpp:2157` does.
- There is no loading screen, so the window freezes on its first frame through step 3. Even without any speed-up, a
  `MoviePlayer` loading screen (or a Slate widget added before `LoadMap`) would make the wait look intended.

## Shaders and PSOs

- The editor's `-game`, the only way the game has run, compiles shaders on demand and fills the DDC. The first start
  after an engine or material change is dominated by that, and no game code can fix it. Compare starts on a warm DDC.
- **PSO precaching** (`r.PSOPrecaching`) is on by default in UE 5.x for DX12 and Vulkan. Precaching starts when a
  component is created (`PrecachePSOs` at registration). This game makes most of its components in C++ during step 3,
  so the precache requests all land in the first frames. Keep the engine's defaults. Do not set
  `r.PSOPrecache.ProxyCreationWhenPSOReady=0`: with the default, a mesh whose PSO is still compiling is hidden for a
  few frames instead of stalling the frame.
- A **bundled PSO cache** (`r.ShaderPipelineCache.*`) also covers the PSOs that precaching misses (global shaders,
  materials set at run time on code-built meshes, MIDs). Steps after the first packaged Development build on each
  platform:
  1. Run the package with `-logPSO`, play the benchmark route (`-LyudBench`), then walk the town, open the menus,
     and play through day and night.
  2. Collect `Saved/CollectedPSOs/*.rec.upipelinecache` and the cook's `*.shk` files.
  3. Run `UnrealEditor-Cmd ... -run=ShaderPipelineCacheTools expand ... ` to make the `.spc`.
  4. Put the result in `Build/<Platform>/PipelineCaches/` and cook again.
  `r.ShaderPipelineCache.Enabled` is on by default. Nothing needs to change in the project's ini until a recorded
  cache exists. Metal: PSO precaching on Metal in 5.8 is assumed, not verified.

## Changed here

### Finding 3: one parse of `city_plan.json` a run (641a67d3)

`World/LyudJsonCache.h` / `.cpp`: `LyudJsonCache::Get(ContentRelative, &Result)` reads and parses a Content file the
first time and hands every later caller the same `FJsonObject` root. It is read-only by contract: nobody may change the
DOM. Each `Get` stats the file (time stamp and size), so a plan rewritten by `tools/city_plan.py` while the editor runs is
parsed again on the next `Get`. `Dev.Reload` (and the dev panel's quests.reload action) also calls
`LyudJsonCache::Invalidate()`. The cache lives for the whole run, so the second build of the world after Continue or Load
(finding 1) parses nothing.

Readers moved to it, each with its old fields, fallbacks and log lines:

- `World/LyudCityWindows.cpp` `Build` (log `CITY windows: no <path>` on a missing or unparsable file, as before).
- `Festival/LyudFestivalTown.cpp` (bunting; `Festivals: no city plan, no street bunting`).
- `Fishing/FishingPlaces.cpp` `PlanPoints` (silent, as before).
- `Festival/LyudFestival.cpp` `PlanSpots`, also for `PeopleData/town_plan.json`. It kept its own spot list, and
  still does. Its one write into the DOM (adding `"id"` to spots given as a JSON object map, which `city_plan.json` does not
  use) now copies the spot first.
- `Dev/LyudDev.cpp` `ReadCityPlan`, the fifth reader, run when the dev panel's teleports are first read (still warns
  `DEV <path> does not parse` only on bad JSON).

Estimated saving, not measured: the first world parses 0.95 MB once instead of four times, and the world rebuilt after
Continue or Load parses nothing instead of four times. At a rule-of-thumb 10-20 ms per MB for `FJsonSerializer`, that is
about 30-55 ms off the first `BeginPlay` frame and 40-75 ms off the second. The cost is that the DOM (several MB in
memory, a guess) stays alive for the run instead of being freed after each reader. The festivals already kept the spots'
part of it alive.

### Finding 4: the people's data is parsed once, on the game thread (not changed)

`UPeopleLifeSubsystem::Start` (`People/PeopleLife.cpp:215`), called from `Tick` after `StartDelay`, runs
`LP::FWorld::Load` (`People/PeopleSim.cpp:132`). That reads each file with `std::ifstream` and parses it once with the
sim's own parser (`People/MiniJson.h`, not `FJsonSerializer`): `people_places`, `activities`, `people`, `town_places`,
`townsfolk`, `winter_spots`, `yard_spots`, `sailing_spots`, `ship_places`, `ship_activities`, `ship_people`, plus the
walk grid from `AnimalsData`. No file there is parsed twice. `town_plan.json` is not part of it: only the festivals read
it, and only when a venue is not found in the city plan. `people_places.json` is parsed a second time by
`Bikes/LyudBikeSubsystem.cpp:196` with `FJsonSerializer`, for the stairs' lobbies. That is a different parser and DOM, so
the parse cannot be shared without porting one reader to the other parser. It is 0.5 MB, roughly 5-10 ms.

What moving the load to a worker would need (not done):

1. Split `Start` in two. A launch step fills `Opt` and `bLoadTown` on the game thread, then `UE::Tasks::Launch` runs
   `FWorld::Load` on a fresh `TPimplPtr<FWorld>`, owned by the task until it finishes. A finish step, polled in `Tick`
   (`bStarted` stays false until then), moves it into `Sim` and runs the rest of today's `Start` (the flat and window
   indexes, and everything else after `Sim = MoveTemp(W)`) on the game thread.
2. `FWorld::Load` must touch nothing outside its `FWorld`. `MiniJson.h` has only `static const FValue None` locals,
   which are safe, but `PeopleSim.cpp` and the walk grid loader have to be checked for statics and logging.
3. Everything that reads `Sim`, or assumes `Start` returned true in the same frame (save restore through `SyncMemory`
   and the memory restore, dev commands, festivals that ask for people, bikes' `SimIndex`), has to handle the
   "loading" state. Most already handle "not started", because of `StartDelay`.
4. `Deinitialize` and `Stop` have to wait for or cancel a task in flight, so that it does not write into a dead
   subsystem. Hold the task handle and `Wait()` on it there.
5. Packaging fix F2 (`std::ifstream` -> `FFileHelper`, docs/packaging.md) is needed in any case. `FFileHelper` is
   safe off the game thread.

### Other data files read in more than one place (not changed)

A grep for `LoadFileToString` with `FJsonSerializer` over the same Content file finds only small files besides the city
plan: `Spacecraft/kit.json` (73 KB, 3 readers), `South/south.json` (41 KB, 2), `City/sailing.json` (45 KB, 2),
`Cruise/cruise.json` (26 KB, 3), `PeopleData/festivals.json` (26 KB, 2, one of them with the calendar's own parser),
`Food/food.json`, `PeopleData/counters.json`, `Transport/lobby.json`, `Spacecraft/records.json`, `quests.json` (all
under 10 KB, or read by the dev panel only). Together they cost about 1-3 ms. Most are read outside the first frame
(Europa, the cruise), so they were left alone. Any of them can move to `LyudJsonCache::Get` once its readers are checked
for writes into the DOM.

The rest of the start path (findings 1, 2 and 5) is unchanged: every one of those touches a system's own start order or
threading and needs a profile before and after.
