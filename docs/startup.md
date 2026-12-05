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

Nothing in code. Every fix above touches a system's own start order or threading and needs a profile before and after.
Finding 1 has a design below, not an implementation: no variant was safe to ship without running the game.

## Finding 1: Continue at start-up without a second world build (design, 2026-12-05)

### What the code does today

- The save system lives on the GameInstance (`ULyudSaveSubsystem`, `LyudSave.h:140-210`): `Pending` (the slot being
  loaded), `ClockBase`, `bPendingNewGame`, `bTravelling`, `bMainMenuShown`, and weak pointers to registered save objects.
  Everything else (the calendar, every sim, every built thing) is in the world and dies with it.
- `ULyudGameMenuSubsystem::OnWorldBeginPlay` (`LyudGameMenu.cpp:51`) calls `NotifyWorldBeginPlay`, then opens the main
  menu once per run (`:90-104`) and pauses the world (`Open`, `:157`). World subsystems run `OnWorldBeginPlay` before the
  actors' `BeginPlay`, in the same frame, so the menu opens after nothing but is shown after everything is built.
- Continue (`GameMenu/SLyudGameMenu.cpp:185`) and Load (`:671`) call `LoadSlot` (`LyudSave.cpp:187-198`): `Pending = Save`,
  `OpenLevel(Save->Map)`. In the new world `NotifyWorldBeginPlay` (`:239-269`) sets the clock and the "Calendar" record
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

- No saves, fresh start: the menu appears over the town as before; New game closes it at once.
- With a save, fresh start: a black menu (no town log lines like `... built in N ms` before the choice). Continue: one
  town build, the player is at the saved spot, the date, quests and inventory match. Load (pick an older slot): the same.
  New game: one town build, the clock at 0, no quest progress.
- Mid-game: Esc, Load a slot: a reload as today, and the state is restored. Esc, New game: a reload as today.
- Tests: `unreal/scripts/test_*.sh` pass a map and `lyud.MainMenuOnStart=0`, so they keep the town path.

