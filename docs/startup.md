# Startup time: what the game does before the first playable frame

State on 2026-12-05. This is a reading of the code, not a measurement. Nobody has timed a start yet, and no
cooked build exists. Done since 2026-12-04: findings 3, 4 and 5 (the city plan parsed once; the people's data, the
lip-sync and the text tables parsed on workers), finding 2 in part (far grass patches after the first frame), and
the graphics levels applied before the first map. Open: finding 1 (a design below), the rest of finding 2, and the
measurements at the end. `file:line` is relative to `unreal/Lyudmilovsk/Source/Lyudmilovsk/Private`. Measure before
fixing: `-trace=default,loadtime` plus Unreal Insights, or the `... built in N ms` lines the builders already log.

## The path

1. The engine starts. `Lyudmilovsk.cpp` is the default game module: no work of its own. Engine subsystems load. The
   game has no GameInstance class (`GameInstanceClass=/Script/Engine.GameInstance`), and the game mode is a Blueprint.
   At `FCoreDelegates::OnPostEngineInit`, before `GEngine->Start()` loads the first map, the game applies the player's
   graphics levels (`LyudGraphics::ApplyBeforeFirstFrame`, docs/graphics.md "What runs where") and starts the text
   tables' worker parse (`LyudText::Prefetch`, finding 5).
2. `Lvl_Scene01` loads. The map itself refers to little; nearly everything in the town is built in C++.
3. `UWorld::BeginPlay`: the game's world subsystems (102 classes, 72 of them with their own `OnWorldBeginPlay`, grep of
   2026-12-05) run `OnWorldBeginPlay`, then every actor runs `BeginPlay`, all in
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
| 1 | **A returning player waits for the whole world twice.** The world is built behind the start menu, and Continue or Load opens the same map again. Everything in 2-3 is torn down and built a second time. | `LyudGameMenu.cpp:90-95`, `GameMenu/SLyudGameMenu.cpp:185`, `LyudSave.cpp:187-198` (also `NewGame` `:201-212` from the pause menu) | **Done, behind `lyud.FrontEnd` (untested on hardware):** with saves on disk the start menu opens on `/Engine/Maps/Entry` and `Lvl_Scene01` is opened once, after the choice, with the save pending. See finding 1 below. The alternative is to apply a save in place when the world has not run yet, but every system's restore path assumes a fresh world (docs/perfhunt/r2_save.md), so that is not safe without that audit. |
| 2 | **Every procedural builder runs in the first `BeginPlay` frame.** Grass patches scatter up to 400k tufts, with a line trace per ground cell and a `TActorIterator` ignore list per patch. Forests lay out their trees with a trace per tree. The public spaces, railway track, city windows and other builders also run there. One frame of many seconds. | `Plants/ProceduralGrass.cpp:580-587` -> `Scatter` `:338`, traces `:380-401`, `MaxTufts` `:418`; `Plants/ProceduralForest.cpp:321-325` -> `Scatter`, trace `:274`; `City/LyudPublicSpaces.cpp:1157`, `Build` `:158` (log `:639`); `Railway/LyudRailTrack.cpp:121`; `World/LyudCityWindows.cpp:391-404` | Spread the start over frames behind a loading screen: a queue of builders a frame, nearest to the player first, with the menu or a loading screen up until the queue is empty. Grass: trace against `ECC_WorldStatic` object types instead of the ignore list (docs/perfhunt/plants.md PL-16), and `Reserve` the instance arrays. The bakes are already on workers (`Plants/TreeBakeCache.cpp:64-70`). **Partly done (2026-12-05):** far grass patches build in later frames behind the menu, one ignore list a frame; see "Finding 2" below. |
| 3 | **`City/city_plan.json` (0.95 MB) is parsed into a JSON DOM four times on the game thread.** | `World/LyudCityWindows.cpp:71`, `Festival/LyudFestivalTown.cpp:127`, `Fishing/FishingPlaces.cpp:38`, `Festival/LyudFestival.cpp:348` (that one caches for itself only, `:1603`) | **Done (641a67d3):** `LyudJsonCache::Get(TEXT("City/city_plan.json"))` (`World/LyudJsonCache.h`), one parse a run shared by all of them and the dev panel. See "Changed here". |
| 4 | **The people's data (~3.9 MB of JSON) is read and parsed on the game thread** when the life starts. That is the first seconds of play, a hitch rather than load time: `town_places.json` 2.0 MB, `townsfolk.json` 0.76, `people_places.json` 0.50, `ship_places.json` 0.32, `town_plan.json` 0.38. | `People/PeopleLife.cpp:215-224` -> `People/PeopleSim.cpp:143-174` | Parse on a worker (`UE::Tasks::Launch`) and hand the finished `FWorld` to the game thread, as `City/LyudCityThings.cpp:69` already does for `interiors.json` (1.9 MB). The sim is plain C++ with no UObjects, so this is a contained change. It also needs packaging fix F2 (`std::ifstream` -> `FFileHelper`, docs/packaging.md). **Done (2026-12-05):** parsed on a worker from `OnWorldBeginPlay`, with F2 for the people; see "Finding 4" below. |
| 5 | **The localization tables** are parsed on the first `LyudText::Get`: `strings_ru.json` plus every subfolder table (`city` 2.3 MB, `quests` 0.37, `barks` 0.29 ...), about 3.5 MB for Russian. In English or Japanese, the first key missing from that language's table loads all of Russian too, as the fallback, so about 7 MB. There is also a directory listing. Then there is the lip-sync table (0.55-0.63 MB) at the first spoken line. | `LyudText.cpp:79-108`, `:201-204`; `People/LyudBodyAnim.cpp:65-80` | Keep `tools/check_localization.py` at zero missing keys so the fallback table is never loaded. Later, bake the tables to a binary `.bin` with `tools/check_localization.py`. Parse lip-sync on a worker at world start. **Lip-sync done (2026-12-05):** the current language's table is parsed on a worker from `UPeopleLifeSubsystem::OnWorldBeginPlay`; see "Finding 5" below. **Text tables done (2026-12-05):** read on workers from engine init; see "Finding 5: the text tables" below. |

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

### Finding 4: the people's data is parsed on a worker (2026-12-05, not yet run)

`UPeopleLifeSubsystem::OnWorldBeginPlay` (`People/PeopleLife.cpp`), when the life is wanted and `lyud.People` is on,
calls `LaunchSimLoad`: on the game thread it makes a fresh `LP::FWorld` (`NewSimWorld`: `Opt.SettleBatch` and the
`FFileHelper` reader of packaging fix F2) and the two full data paths, then `UE::Tasks::Launch` runs
`FWorld::Load` (`People/PeopleSim.cpp`) into a `FPeopleSimLoad` job held by `TSharedPtr<..., ThreadSafe>`. The job is
the same pattern as `City/LyudCityThings.cpp` `FLyudCityLoad`: `bDone` is stored last with release order.

`Start` (from `Tick`, after `StartDelay`, so at least 0.5 s of game time and the whole `BeginPlay` frame later) takes
the job. If the task is not done it `Wait()`s and logs `PeopleLife: waited N ms for the data parse`; either way it logs
`PeopleLife: data parsed on a worker in N ms`, then moves the `FWorld` into `Sim` and runs everything after it on the
game thread as before. A failed parse logs the same `PeopleLife: <error>` warning and returns false, as before. Nothing
outside `Start` reads the parsed data before `Sim` is set, and every reader of `Sim` already handles "not started",
because of `StartDelay`. A second `Start` (`lyud.People` 0 then 1) finds no job and loads on the game thread, as before.

Safety: the task captures only the job and two `std::string` paths, never `this`. `FWorld::Load` touches only its own
`FWorld` (and its walk grid); the statics in `PeopleSim.cpp` and `MiniJson.h` are `const` magic statics or
`thread_local`. No UObject, config or calendar is read on the worker: the calendar, weather and saves are applied in
`Start`. `Deinitialize` drops the job and the task handle; a parse still running finishes into its own job and is freed
with it.

Behind the start menu the world is paused, so `Start` waits for Continue or New game while the parse finishes. After
Continue or Load the new world launches its own parse (the first one is dropped with the old world).

Not measured. Expected: the ~3.9 MB parse (tens of ms to some hundreds) leaves the first frame of play and overlaps the
`BeginPlay` builders; `Start` still does the flat and window indexes, homes and settling on the game thread.

### Finding 5: the lip-sync table is parsed on a worker (2026-12-05, not yet run)

`ULyudBodyAnimInstance::PrefetchLipSync` (`People/LyudBodyAnim.cpp`), called from `UPeopleLifeSubsystem::OnWorldBeginPlay`,
starts `ParseLipSync` for `LyudText::Language()` on a worker into its own `FLipSyncJob`. `LipSyncFor`, at the first spoken
line, takes the job (waiting if needed: `LipSync: waited N ms for the <lang> table`, then `LipSync: <lang> table parsed on a
worker in N ms, K lines`). The cache and the pending list are game-thread statics, as the cache was. Only the current
language is prefetched; the Russian fallback for a line missing from it is still parsed on demand, as before. The tables
live for the run, so the world after Continue starts no second parse. The text tables: see the next section.

### Finding 5: the text tables are read on workers (2026-12-05, not yet run)

`LyudText::Prefetch` (`LyudText.cpp`) starts one `UE::Tasks` job per language, for the current language and, when that is not
Russian, for Russian (the fallback). It runs at `FCoreDelegates::OnPostEngineInit` (not in commandlets; bound at `EDelayedRegisterRunPhase::StartOfEnginePreInit`.
`EndOfEngineInit` would be too late: a packaged game loads its default map in `GEngine->Start()`, before that phase), from
`LyudSettings::ApplySaved` when a saved language is set, and from `Reload`. Each job owns its `FTableJob`: the folder path
is resolved on the game thread, and the worker lists the subfolders, reads the files, parses them and merges them in the old
order (the main table first, then each subfolder; hand-written keys win). The game thread reads the job only after its
task has completed. `Table()` (game thread only, as before) takes a pending job first, waiting if needed
(`LyudText: waited N ms for the <lang> table`, then `LyudText: <lang> table parsed on a worker in N ms, F files, K keys`). If
no job was started (`lyud.Language` typed in the console), it parses on the game thread as before and logs
`... parsed on the game thread ...`. `Get` copies the string into a new `FText`, so no reference into a table escapes.

`Reload` (every level start, and the menu's language change) no longer drops the tables. It starts a re-check job for each
cached language: the job stats every file of the table (path, size, modification time) and parses again only if that
signature changed. Otherwise the parsed table stays (`Verbose` log line). An edited table still shows from the first `Get`
of the next level, and a level start in a cooked build no longer parses 3.5-7 MB again. The re-check, about 40 stats, is
the only wait at a level start. Expected gain: the 3.5 MB (ru) or 7 MB (en/ja) parse, estimated at 50-150 ms on the game
thread at the first `Get`, plus the same again at each later level start (Continue), moves to workers. The first world only
waits if its first word comes before the worker is done, and the job starts before the map loads.

### Other data files read in more than one place (not changed)

A grep for `LoadFileToString` with `FJsonSerializer` over the same Content file finds only small files besides the city
plan: `Spacecraft/kit.json` (73 KB, 3 readers), `South/south.json` (41 KB, 2), `City/sailing.json` (45 KB, 2),
`Cruise/cruise.json` (26 KB, 3), `PeopleData/festivals.json` (26 KB, 2, one of them with the calendar's own parser),
`Food/food.json`, `PeopleData/counters.json`, `Transport/lobby.json`, `Spacecraft/records.json`, `quests.json` (all
under 10 KB, or read by the dev panel only). Together they cost about 1-3 ms. Most are read outside the first frame
(Europa, the cruise), so they were left alone. Any of them can move to `LyudJsonCache::Get` once its readers are checked
for writes into the DOM.

The rest of the start path is unchanged: finding 1 (designed below, not built) and finding 2 beyond the grass (the
forests' layout and the other builders, below). Each touches a system's own start order or threading and needs a
profile before and after.

Finding 1 is implemented behind `lyud.FrontEnd` (2026-12-05, not yet run on a Mac): see "Status" in its section below.

## Finding 1: Continue at start-up without a second world build (design, 2026-12-05)

### Status: implemented behind `lyud.FrontEnd` (2026-12-05, compiled by nobody yet, not run)

How it differs from the design below:

- **One switch.** `lyud.FrontEnd` (default 1, `World/LyudFrontEnd.cpp`). It is read once, in `ULyudSaveSubsystem::Initialize`,
  before the first map opens. Turn it off with `-LyudNoFrontEnd`, `-dpcvars=lyud.FrontEnd=0`, or
  `[ConsoleVariables] lyud.FrontEnd=0` in `Config/DefaultEngine.ini` (or the user's `Engine.ini`). Off means the old start
  exactly. It never switches on in the editor or PIE (`GIsEditor`), commandlets, dedicated servers, without rendering
  (`-nullrhi`), `-unattended`, `-RenderOffscreen`, `-LyudBench`, with a map as the first command-line token (every test
  script), with `lyud.MainMenuOnStart 0`, or when no slot in the index has its file on disk. The log says
  `FrontEnd: on ...` or `FrontEnd: off (<why>)`.
- **No scattered guards.** Every town world subsystem (98 of them) now derives from `ULyudTownSubsystem` or
  `ULyudTownTickableSubsystem` (`World/LyudFrontEnd.h`). Their `ShouldCreateSubsystem` returns false on the front end's world,
  so these subsystems do not exist there: no `Initialize`, `OnWorldBeginPlay`, or tick. The 16 subsystems with their own
  `ShouldCreateSubsystem` that do not call `Super`, and the three that `return true`, got a one-line
  `!LyudWorld::IsFrontEnd(...)`. Only `ULyudGameMenuSubsystem`, `UGameCalendar` and `ULyudGraphicsSubsystem` are created on
  the front end. A new town subsystem should derive from one of the two bases. `LyudWorld::IsFrontEnd(World)` is true only
  while the front end is on and the world is `/Engine/Maps/Entry`.
- **No hero on the front end.** For the front end, the global default game mode is set to the engine's
  `/Script/Engine.GameModeBase` (a hidden `ADefaultPawn`, a plain `APlayerController`, no hero, no hero input, no HUD
  subsystem). The project's `GameDefaultMap` and `GlobalDefaultGameMode` are put back in `NotifyWorldBeginPlay` on the
  front end, so the town gets `BP_FirstPersonGameMode` as before.
- **The menu there** (`LyudGameMenu.cpp`): always the main page, no on-screen menu button, Esc and F10 do not open the
  pause menu, `Close` does nothing (the menu stays until the town opens), and `SaveToSlot` refuses. New game calls
  `NewGame()`, which opens the town map (`LyudWorld::TownMap()`). Continue and Load are unchanged.
- **Cooking.** `+MapsToCook=(FilePath="/Engine/Maps/Entry")` was added to `Config/DefaultGame.ini`. A search did not confirm
  whether the cooker picks up `ServerDefaultMap` by itself when `MapsToCook` is set. The map is tiny, so it is listed.

Compile risks (not built here): the new module dependency `EngineSettings` (`Lyudmilovsk.Build.cs`), and
`UGameMapsSettings::Get/SetGlobalDefaultGameMode` and `SetGameDefaultMap` (5.x statics). UHT has to accept the two
abstract bases and the base swap in 98 headers (each header now includes `World/LyudFrontEnd.h` before its
`.generated.h`). If the front end misbehaves at run time, `-LyudNoFrontEnd` restores the old start without a rebuild.

### What the code does today

- The save system lives on the GameInstance (`ULyudSaveSubsystem`, `LyudSave.h:140-210`): `Pending` (the slot being
  loaded), `ClockBase`, `bPendingNewGame`, `bTravelling`, `bMainMenuShown`, and weak pointers to registered save objects.
  Everything else (the calendar, every sim, every built thing) is in the world and dies with it.
- `ULyudGameMenuSubsystem::OnWorldBeginPlay` (`LyudGameMenu.cpp:51`) calls `NotifyWorldBeginPlay`, then opens the main
  menu once per run (`:90-104`) and pauses the world (`Open`, `:143`). World subsystems run `OnWorldBeginPlay` before the
  actors' `BeginPlay`, in the same frame, so the menu opens after nothing but is shown after everything is built.
- Continue (`GameMenu/SLyudGameMenu.cpp:185`) and Load (`:671`) call `LoadSlot` (`LyudSave.cpp:187-198`): `Pending = Save`,
  `OpenLevel(Save->Map)`. In the new world `NotifyWorldBeginPlay` (`:238-269`) sets the clock and the "Calendar" record
  **before** the builders run (so plants, sky, weather, birds are built for the save's date), and `ApplyPending` (`:271`)
  restores the player, the actors by name, the registered objects, and fires `OnAfterLoad` (19 listeners) on the next tick.
- New game at start-up only closes the menu (`SLyudGameMenu.cpp:196-199`). From the pause menu it is `NewGame`
  (`LyudSave.cpp:201-212`): a reload with `bPendingNewGame`, which fires `OnNewGame` (17 listeners: `StartOver`, `Reset`).
- Why `OpenLevel`: there is no comment, and the history is squashed (`git log -S OpenLevel` finds only a merge). It is the
  usual "load = fresh world + restore" pattern. Every restore path is written for a fresh world (docs/perfhunt/r2_save.md).

### Rejected: apply the save in place in the pristine start-up world

The world behind the start menu is paused from its first frame (no ticks, timers or sims have run), so it looks safe.
It is not, because the world was built for the **new game's date**, not the save's:
- `UGameCalendar` is used by 85 files and has no "date changed" event. Systems read the date once while building in
  `BeginPlay`/`OnWorldBeginPlay`: bird population and bird ids (`Birds/BirdSim.cpp:628-700`, see SV-6: trust would land on
  other birds), winter (`Winter/LyudWinter.cpp:256`), festivals, plants, the sky, the weather.
  `NotifyWorldBeginPlay` exists to avoid exactly this (SV-7).
- Making this safe means an audit of every calendar reader plus a "rebuild for date" path in each one, and that is more
  work than a front end.

### Chosen design: a front end on an empty map, only when there is something to continue

The first world is the engine's empty `/Engine/Maps/Entry` (it ships with the engine, and `ServerDefaultMap` in
`Config/DefaultEngine.ini:15` already points at it). The start menu opens there, and `Lvl_Scene01` is opened once, after
the choice. Players with no saves keep today's path (the menu over the built town, and New game is instant).

1. `LyudSave.h` / `LyudSave.cpp`: add `virtual void Initialize(FSubsystemCollectionBase&) override` to
   `ULyudSaveSubsystem`. It runs in `UGameInstance::Init`, before `StartGameInstance` opens the default map. If
   `!GIsEditor`, `lyud.MainMenuOnStart` wants the menu (move the cvar out of `LyudGameMenu.cpp:23` into a shared header),
   and `LoadIndex()->Slots.Num() > 0`, then remember `TownMap = UGameMapsSettings::GetGameDefaultMap()` and call
   `UGameMapsSettings::SetGameDefaultMap(TEXT("/Engine/Maps/Entry"))` (`GameMapsSettings.h`; a map given on the command
   line, as every test script does, still wins in `StartGameInstance`). Add `bool IsFrontEnd(const UWorld*)` (map ==
   `/Engine/Maps/Entry` and `bFrontEndActive`).
2. `LyudSave.cpp:201` `NewGame()`: open `TownMap` when `IsFrontEnd(World)`, otherwise `MapOf(World)` as today.
3. `SLyudGameMenu.cpp:196`: at start-up, New game calls `Saves()->NewGame()` when on the front end, and `Close()` otherwise.
   Continue and Load need no change: `LoadSlot` already opens `Save->Map`.
4. `LyudGameMenu.cpp`: on the front end, never open the pause menu (`HandleKey` `:257` returns false when the main menu is not
   open), and hide the on-screen menu button. Optionally add a backdrop image under the menu (the world is black).
5. Gate the world subsystems that do not check the map yet. Each should return early from `OnWorldBeginPlay` when
   `IsFrontEnd` is true. They are (`Private/`): AtonComputer.cpp:204, NpcDialogue.cpp:973, BirdTame.cpp:262,
   Topi/LyudTopi.cpp:1080, Kitchen/LyudKitchen.cpp:121, LyudInventory.cpp:1011, Plants/ForestFloor.cpp:315,
   Plants/VinePlantings.cpp:60, Music/LyudMusic.cpp:115, Music/LyudInstruments.cpp:114, Railway/LyudTrainPassenger.cpp:115,
   Cruise/LyudShipPoker.cpp:77, Food/LyudFood.cpp:207, Sea/LyudBeach.cpp:322, Sea/LyudSea.cpp:1303, Food/LyudStalls.cpp:26,
   Cruise/LyudCruiseScenery.cpp:111, Animals/AnimalFriends.cpp:333, Plants/PlantDevTool.cpp:603,
   People/LyudTownRumours.cpp:62, People/LyudBodyAnim.cpp:1281, Birds/BirdFlightSubsystem.cpp:910, Birds/CorvidLife.cpp:74,
   UI/LyudQuestDirector.cpp:185, Photo/LyudPhoto.cpp:384, People/LyudFriends.cpp:87, Birds/BirdFeeder.cpp:366,
   People/TownTalk.cpp:370, People/CounterTrade.cpp:25, Look/LyudLook.cpp:113, Fishing/LyudFishing.cpp:606,
   UI/LyudGameScreen.cpp:87, City/LyudCinema.cpp:67, Kite/LyudKite.cpp:744, Sky/LyudSunGlare.cpp:233,
   Home/LyudHeroRoom.cpp:114, North/LyudNorth.cpp:174, Audio/LyudSoundscape.cpp:154, Rounds/LyudRounds.cpp:112,
   Transport/LyudFrontDoor.cpp:60, Sailing/LyudSailing.cpp:152, South/LyudSouthUses.cpp:370, South/LyudLighthouse.cpp:831,
   City/LyudTownPaper.cpp:87, Winter/LyudWinter.cpp:256, Letters/LyudLetters.cpp:189, Winter/LyudWinterPlay.cpp:206,
   Sky/LyudRareSky.cpp:387, Garden/LyudGarden.cpp:114. Do not gate `LyudGameMenu`, `GameCalendar` or `LyudGraphics`.
   Regenerate the list with: `grep -rln "::OnWorldBeginPlay" Private` minus the files that already check `Lvl_Scene01`.
   Also check the subsystems that build in `Initialize`/`PostInitialize`, and the hero pawn (`BP_FirstPersonGameMode`
   spawns it at the origin of the empty map; it is frozen by the pause, but its C++ components still run `BeginPlay`).
   Subsystems that run `RegisterSaveObject` or bind `OnNewGame` on the front end are harmless: the weak pointers die with
   that world, and the town world registers again.
6. `Config/DefaultGame.ini:9`: `+MapsToCook=(FilePath="/Engine/Maps/Entry")`, so a packaged build has the map.
7. The clock: the front end is paused from its first frame, so `NotifyWorldEnding` adds about 0 s to `ClockBase`. New game
   resets it (`bPendingNewGame`), and Continue sets it from the save (`ApplyPending`).

Mid-game Load and New game from the pause menu do not change: they run in the town, where `IsFrontEnd` is false.

### Test on the Mac (packaged, or `-game` without a map argument)

Run the editor binary as a game without a map:
`"<UE>/Engine/Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor" "$PWD/unreal/Lyudmilovsk/Lyudmilovsk.uproject" -game -log`
(or the packaged `.app`). The log shows `FrontEnd: on` or `FrontEnd: off (<why>)`.

- With a save, check that the log has `LoadMap: /Engine/Maps/Entry`, then after Continue exactly one `LoadMap: /Game/Scene01/Lvl_Scene01`.
- The same with `-LyudNoFrontEnd`: `FrontEnd: off (lyud.FrontEnd 0)`, the old start (the menu over the town, two town builds on Continue).
- On the front end: Esc and F10 do nothing; Settings (language, volumes, graphics) opens and comes back; Quit quits.
- No saves, fresh start: the menu appears over the town as before; New game closes it at once.
- With a save, fresh start: a black menu (no town log lines like `... built in N ms` before the choice). Continue: one
  town build, the player is at the saved spot, the date, quests and inventory match. Load (pick an older slot): the same.
  New game: one town build, the clock at 0, no quest progress.
- Mid-game: Esc, Load a slot: a reload as today, and the state is restored. Esc, New game: a reload as today.
- Tests: `unreal/scripts/test_*.sh` pass a map and `lyud.MainMenuOnStart=0`, so they keep the town path.


## Finding 2: the builders in the first frame (inventory and first changes, 2026-12-05)

### Inventory (code reading; counts from `tools/world_map.py`, costs are guesses for a slow laptop CPU)

Everything below runs in the one `UWorld::BeginPlay` frame: the world subsystems' `OnWorldBeginPlay` first, then every
level actor's `BeginPlay`. `file:line` as above.

| # | Builder | Work | Guess | Time-sliced? |
|---|---|---|---|---|
| 1 | Grass patches, `AProceduralGrass::BeginPlay` -> `Rebuild` (`Plants/ProceduralGrass.cpp`) | 87 grass patches (166 with herbs; the 79 herb patches already build only when the camera comes near). Each one builds its own tuft mesh and MID, walks every actor 3x for the ignore list, runs about 1 000 down traces (2 m grid over 60 x 60 m: about 86k in all), hashes 20k-200k cells (Turf: 55 a m2), and adds the tufts to two ISMs plus one `SetCustomDataValue` per tuft. That is about 2-3M instances in all. | 1.5-4 s | **Now yes, from the player's distance** (below) |
| 2 | Forests, `AProceduralForest::BeginPlay` -> `Scatter` (`Plants/ProceduralForest.cpp`) | 345 tiles, about 101k trees. One down trace per kept tree (about 100k) and an ignore list over every actor 4x per tile. The bakes are on workers (`TreeBakeCache`), and instances go in a kind at a time later (`SyncBakes`). | 1-3 s | Bakes and quality changes are sliced. Layout is not, because birds, animals, the forest floor, winter and the soundscape read `ForEachTree` from the start. |
| 3 | Public spaces, `ULyudPublicSpotsSubsystem::OnWorldBeginPlay` -> `ALyudPublicSpaces::Build` (`City/LyudPublicSpaces.cpp:158`) | Blocks, prop sets from mesh kits, lamps, trees (into one spawned forest) and plants. Logs `LyudPublicSpaces: ... built in N ms`. | 0.2-1 s | no |
| 4 | Railway track, `ULyudRailwaySubsystem::Start` -> `ALyudRailTrack::Build` (`Railway/LyudRailTrack.cpp:110`) | Chunks, sleepers and masts as mesh kits with collision. Logs `Railway: track built in N ms`. | 0.1-0.5 s | no |
| 5 | City windows, wires, cable-car network, poplars (`World/LyudCityWindows.cpp`, `World/LyudWires.cpp`, `Transport/LyudTransport.cpp`, `Festival/LyudFestivalTown.cpp` `PlantTownPoplars`) | Code-built meshes from `city_plan.json` and the network files. | 0.1-0.5 s each | no |
| - | Smaller: `Plants/VinePlantings.cpp:60` (walks every `AStaticMeshActor` once per planting), `Sea/LyudSea.cpp` (walks every actor's components once), `AForestFloor::BeginPlay` (one actor walk), the synchronous loads listed above | | tens of ms | |
| - | Already sliced: the wind's relief grid (`Weather/LyudWind.cpp`, `lyud.Wind.ReliefBudgetMs` ms a frame), the sea's depth map (`Sea/LyudSea.cpp:41`), tree bakes, herb patches, Topi's grass (spawned near the player at run time), `interiors.json` (on a worker) | | | yes |

### Changed here

1. **`ULyudStartupQueue`** (`World/LyudStartupQueue.h/.cpp`, a world subsystem that ticks while paused). In the world's
   first frame a builder may `Defer` its work. The queue runs it in the next frames, nearest to the player first, within
   `lyud.Startup.BudgetMs` (6) of game-thread time a frame, or `lyud.Startup.MenuBudgetMs` (30) while the world is paused.
   The start menu pauses the world, so at game start the work goes on behind the menu. At least one job runs each
   frame. A Continue or Load from the start menu tears that world down. Its unfinished far work is dropped
   (`Startup queue: world ends with N deferred jobs not run`), and the town is built again from the save's place. The
   focus is the pending save's player (new `ULyudSaveSubsystem::GetPendingPlayerLocation`), else the pawn, else a
   `PlayerStart`. `lyud.Startup.Defer 0` puts everything back in the first frame (A/B).
2. **Grass patches use it.** A patch farther than `max(lyud.Startup.NearM = 150 m, its far ring's cull distance x 1.2)`
   from the focus is queued. Nearer ones build in `BeginPlay` as before, so the ground around the spawn is never bare.
   **Placement is identical.** A tuft's place, size and dryness come from `Hash01(Seed, cell, k)` of its own world cell. There
   is no RNG stream whose order could change. The ground traces skip the same set of actors. The deferred patches also run the
   same `Rebuild` (tuft mesh, ISM fill and season) and add their instances in one `AddInstances` and one
   `MarkRenderStateDirty` per patch, as before. The one difference: a deferred patch traces after every `BeginPlay` has run. If an actor
   whose `BeginPlay` came after the patch's builds Visibility-blocking collision inside the patch, the patch now sees it,
   as it would with any other actor order. Subsystem builders (public spaces, railway, ...) build in `OnWorldBeginPlay`,
   before any actor, so they are seen either way.
3. **One ignore list per frame** for the plants' ground traces: `ULyudStartupQueue::PlantGroundQuery`. Each grass patch
   walked every actor 3x and each forest walked them 4x to collect the same plant, fruit, grass (and forest) actors. That was
   about 1 600 actor walks in the first frame. Now each list is collected once and reused while the frame and the world's actor
   count stay the same. A destroyed actor's slot in `ULevel::Actors` is nulled, so within a frame the count changes only
   with a spawn. Outside a game world (the editor's preview) each builder still collects its own.
4. **Mac cold start, 2026-12-05: nothing reported.** The log said `0 jobs deferred`, `no builder reported at begin play` and
   `ground cleared under 14 boxes: 0 grass patches, 0 forests`. Nothing is baked into the saved level, so there is no other
   build path: the tufts' components are transient (`Plants/ProceduralGrass.cpp:85`), `AProceduralForest::Trees` is
   not a `UPROPERTY` (`Public/Plants/ProceduralForest.h:176`), and `OnConstruction` builds only in an `Editor` world
   (`Plants/ProceduralGrass.cpp:600`, `Plants/ProceduralForest.cpp:423`). Every non-herb patch's `BeginPlay` either defers or
   calls `NoteSync` (`Plants/ProceduralGrass.cpp:619-646`), and every forest calls `NoteSync` (`Plants/ProceduralForest.cpp:433-441`).
   Forests are never deferred, so a silent `forests` line means no plant actor began play at all. The likely cause is that
   that machine's `Lvl_Scene01` (built locally, `Content/Scene01/` is git-ignored) has no grass or forest actors:
   `import_world.py` places them (`:127-158`), so the level may be older than they are, or that step failed. The deferral is
   not moot, it is just unmeasured there. `LogStats` now also logs `Startup: the world holds N grass patches ... and M
   forests`. If both are 0, rebuild the level with `unreal/scripts/build_scene01.sh` and measure again.
   Also: the grass's `Samples`/`Near`/`Far` arrays are reserved up front, and the forest's per-tree `Score` array is inline
   (no heap allocation per tree, ~100k of them).

Not changed: the forests' layout (its readers above would need a "not laid out yet" state), the per-tuft
`SetCustomDataValue` loop (fill `PerInstanceSMCustomData` directly only with a profile in hand), and the other builders.

### What to measure (Mac, `-game`, log)

- `Startup: N grass patches built at begin play in X ms; M deferred, built in Y ms over the next frames`
- `Startup: N forests built at begin play in X ms` (layout only; bakes come later)
- `Startup queue: deferred jobs done in X ms of work over F frames, T s after begin play`
- `LyudPublicSpaces: ... built in N ms`, `Railway: track built in N ms`
- A/B: the same with `-ExecCmds="lyud.Startup.Defer 0"`. The first frame should lose about Y ms. Walk to a far meadow
  and compare the tufts with `lyud.Startup.Defer 0` (a screenshot at the same spot): they must match exactly.

Nothing of the above has been timed. Owed on the Mac: one cold and one warm start (DDC filled) with
`-trace=default,loadtime`, the log lines above, and the time from launch to the start menu and from Continue to the
first playable frame, before and after `lyud.Startup.Defer 0`.
