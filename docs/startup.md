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
| 3 | **`City/city_plan.json` (0.95 MB) is parsed into a JSON DOM four times on the game thread.** | `World/LyudCityWindows.cpp:71`, `Festival/LyudFestivalTown.cpp:127`, `Fishing/FishingPlaces.cpp:38`, `Festival/LyudFestival.cpp:348` (that one caches for itself only, `:1603`) | One shared read-only cache per run (for example `LyudJson::Cached(Path)`, cleared when the world ends), or extract each system's few fields into small files with the tool that writes the plan (`tools/city`). Not done here: four owners, and the readers have to be checked to make sure none of them writes to the DOM. |
| 4 | **The people's data (~3.9 MB of JSON) is read and parsed on the game thread** when the life starts. That is the first seconds of play, a hitch rather than load time: `town_places.json` 2.0 MB, `townsfolk.json` 0.76, `people_places.json` 0.50, `ship_places.json` 0.32, `town_plan.json` 0.38. | `People/PeopleLife.cpp:215-224` -> `People/PeopleSim.cpp:143-174` | Parse on a worker (`UE::Tasks::Launch`) and hand the finished `FWorld` to the game thread, as `City/LyudCityThings.cpp:69` already does for `interiors.json` (1.9 MB). The sim is plain C++ with no UObjects, so this is a contained change. It also needs packaging fix F2 (`std::ifstream` -> `FFileHelper`, docs/packaging.md). |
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

Nothing. Every fix above touches a system's own start order or threading and needs a profile before and after.
