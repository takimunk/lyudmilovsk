# Optimization pass 2026-12-04: hardware ("runs on any machine, configures itself")

Branch `perf1204/hardware`. Written in the cloud: nothing compiled, nothing run in Unreal. The Mac checks are in
docs/graphics.md ("Checks on the Mac for this page's 2026-12-04 changes").

## Changes

| where | what | cost removed / gained | risk | how to check in a run |
| --- | --- | --- | --- | --- |
| `Private/UI/LyudGraphics.cpp` `HardwareCap`, `DetectLevel` | Auto on desktops that are not Apple silicon: the engine's quick test is capped by built-in graphics (Low; Medium with a High test result and 16 GB), Steam Deck (Low), the card's memory (<3.5 GB Low, <5.5 Medium, <7.5 High), no SM6 (Medium), 2 / 4 cores (Low / High). Under 12 GB of memory every desktop, Apple too, gets Low (was Medium) | a weak machine no longer starts at a level that needs Lumen and 13-20 GB | medium: five engine APIs new to this file (list below); the thresholds are estimates | the log line `Graphics: Auto on ...` on a fresh install (delete `[Lyudmilovsk.Graphics]` from GameUserSettings.ini); on the M5 Max nothing changes (the Apple branch is the same code) |
| `Private/UI/LyudGraphics.cpp` `UpdateHold`, `HoldFps`, `SetHoldFps`; `Public/UI/LyudGraphics.h`; one row in `Private/GameMenu/SLyudGameMenu.cpp`; `ui.gfx.holdfps` in the three string tables | Auto resolution steps down to 70% of the level's share while the GPU alone is over a 30 fps frame for 4 s; back up after 15 s under 60%. On by default at Low and Medium only | up to half the pixels on a machine that cannot hold 30 fps; one float compare a frame otherwise | low-medium: the look at High and above is untouched unless the player turns it on; plain M1-M4 Macs (Medium) get it by default | docs/graphics.md, check 3 |
| `Config/DefaultScalability.ini` `[ReflectionQuality@0]` | Low is the engine's (no screen-space reflections); was `r.SSR.Quality=1` | one screen-space pass at Low | low; **visible at Low**: the sea mirrors the sky only. One line brings it back | `PRESET=0 tools/bench_gfx.sh ssr1` |
| `Config/DefaultScalability.ini` `[ViewDistanceQuality@*]` | `lyud.North.Range` (already `ECVF_Scalability`, was in no level): 150 / 225 / 300 / 300 / 300 | the North's fumaroles and camp fire sleep sooner at Low and Medium | low | in the North at Low: `lyud.North.Range` reads 150 |
| `Config/DefaultGame.ini` | `bCompressed=True` | smaller packages | low (packages only; none exists yet) | first cook's staged size |
| `tools/check_scalability.py` | runs without the engine: the `lyud.*` keys in full, prints `PARTIAL` (was exit 2) | the check can run in the cloud | none | `python3 tools/check_scalability.py` |
| `tools/bench_gfx.sh` | variants `ssr1 dfao0 noshadow vdist03 clouds035 grass025 sp40 sp35` | measures what is left to cut at Low | none | `PRESET=0 tools/bench_gfx.sh ssr1 dfao0` |
| `docs/graphics.md`, `docs/packaging.md` | Auto's rows, holding the frame rate, weak machines; renderer fallbacks per platform, core counts, minimum machines (estimates), shipping items | - | - | - |

## Not sure it compiles (check these first)

All in `Private/UI/LyudGraphics.cpp`:

1. `GDynamicRHI->RHIGetTextureMemoryStats(Stats)` with `FTextureMemoryStats Stats;` and `Stats.DedicatedVideoMemory`
   (includes `DynamicRHI.h`, `RHIStats.h`, as `Bench/LyudBenchmark.cpp` has them). If 5.8 moved it: the global
   `RHIGetTextureMemoryStats(Stats)`, or drop the three lines (`VideoMB` stays 0 and the card's memory is not used).
2. `GRHIDeviceIsIntegrated`, `GMaxRHIFeatureLevel >= ERHIFeatureLevel::SM6` (`RHIGlobals.h`).
3. `FPlatformMisc::GetEnvironmentVariable(TEXT("SteamDeck")) == TEXT("1")`, `FPlatformMisc::NumberOfCores()`.
4. `RHIGetGPUFrameCycles(0)` (the benchmark calls it the same way), `FApp::GetDeltaTime()`, `World->IsPaused()`,
   `World->GetRealTimeSeconds()` on a `const UWorld*`.
5. `SLyudGameMenu.cpp`: the new row passes a fourth argument (`EVisibility`) to `MakeCycler` as the window row does.

Console variables the config relies on, none new: the scalability file only lost `r.SSR.Quality` at Low and gained a
`lyud.*` key. Keys named in the docs as options and not verified against a 5.8 cvar dump: `r.PSOPrecaching`,
`r.ShaderPipelineCache.Enabled`, `gc.AllowIncrementalReachability`, `r.DynamicRes.*`, the target settings
`SF_VULKAN_SM5`, `SF_METAL_SM5`, `bSkipEditorContent`, `bUseLoggingInShipping`.

## Open

1. **Memory is not in the levels.** The engine's levels already scale render memory (texture pool 400 MB .. 3 GB,
   shadow pages, Lumen's atlas, TSR's history); the world's 13-20 GB is the same at every level. Not addressed here
   (feature folders, and it needs a `memreport -full` on the Mac to rank):
   - `Plants/TreeBakeCache`: every baked kind keeps a static mesh with up to four LODs for the whole run; a level
     could ask for `FirstLod=1` everywhere at Low (the key already has the field) and halve the largest block.
   - `World/LyudPrefetch.h:36`: every body ever loaded stays until the world ends (perfhunt/plants.md PL-17).
   - textures made at play (`UTexture2D::CreateTransient`: bark tiles, maps, signs) are uncompressed and outside the
     streaming pool; `r.Streaming.PoolSize` does not see them.
   - measure a packaged build first: all figures so far are the editor binary's.
2. **Knobs that exist but cannot go into the levels until their definition carries `ECVF_Scalability`** (the engine
   drops a scalability line without it): `lyud.People.TownBodies` (48), `lyud.People.TownDrawDistance` (110),
   `lyud.City.StreetLights` (12), `lyud.Kite.Town` (12), `lyud.Sail.NearBoats` (6), `lyud.ForestFloor.Shadows`,
   `lyud.Corvids.ItemDistance` (60), `lyud.Seabed.Radius`, `lyud.Topi.Workers` (3), `lyud.Topi.BudgetMs` (2),
   `lyud.Topi.Grass`, `lyud.Sea.DepthMapMs` (12), `lyud.Wind.ReliefBudgetMs`, `lyud.Winter.TraceMs`,
   `lyud.Cruise.IslandRange` (18000), `lyud.Birds.Population`, `lyud.Animals.Population` (read at start),
   `lyud.Sun.Glare.Bloom`, `lyud.Sky.SunShafts`. Proposed values at Low: TownBodies 24, TownDrawDistance 70,
   StreetLights 6, Kite.Town 4, NearBoats 3, ForestFloor.Shadows 0, Topi.Workers 1.
   `lyud.Flight.Detail` has the flag and is in no level on purpose: only 0 saves anything (the planet's air shell),
   and the flight home is not where a weak machine struggles.
3. **Heavy features with no scalability knob** (by the audit of console variables: none of theirs carries the flag), by folder: Transport (cabins, hall dressing, boards), Railway (train,
   sea viaduct), Festival (bunting, stalls, crowds, fluff), Winter (snow cover field, ice), Weather (rain and fog
   effects: only on/off `lyud.Rain.Fx`, `lyud.Fog.Fx`), City (public spaces' props, only on/off), Cruise (seascape),
   Europa (ground, ~130 MB of Nanite meshes), Sailing (fleet beyond `NearBoats`), Murmuration (flock size),
   Garden, Diner/Restaurant interiors, Sky (rare sky, sun activity, telescope).
4. **Fixed job counts** on few cores: `Public/Plants/TreeBakeCache.h:80` (`MaxWorkers = 3`, twice that when urgent,
   `Private/Plants/TreeBakeCache.cpp:212`) and `lyud.Topi.Workers` 3 (`Private/Topi/LyudTopi.cpp:38,545`): clamp
   to the task graph's worker count minus one.
5. **Linux and Mac have no shader fallback** (Vulkan SM6 only, Metal SM6 only): a machine without SM6 does not
   start. The lines to add are in docs/packaging.md ("Renderer by platform"); each doubles that platform's shader
   cook, and the format names need checking in the 5.8 editor.
6. **Low's remaining cuts** (forest shadows, distance field AO, view distance 0.3) are a look decision:
   docs/graphics.md "Weak machines" has the table and the benchmark variants.
7. **Auto steps the resolution, not the level.** A level step-down by itself is designed in docs/graphics.md
   ("Holding the frame rate", last paragraph) and not built: it needs an offer on the page, not a silent change.
8. **Device profiles**: desktops have none of their own (`Config/DefaultDeviceProfiles.ini` does not exist), so
   texture LOD groups cannot differ by machine; `r.Streaming.MipBias` at Low is the only texture lever. Worth a file
   only once a Windows build exists to test it on.
9. **Shipping**: no bundled PSO cache, no loading screen, no log file in Shipping (docs/packaging.md "Shipping
   configuration, item by item").

## Gameplay bugs and dead code noticed

- `Config/DefaultGame.ini:5-6` `[/Script/Engine.AssetManagerSettings]` scans `GameFeatureData` in `/Game/Unused` with
  the GameFeatures plugin off: template leftover (already in docs/packaging.md).
- `Config/DefaultEngine.ini:71-83` `AndroidFileServerRuntimeSettings` with a `SecurityToken`: editor boilerplate for
  a platform that is not built; harmless, could go.
- `Config/IOS/IOSScalability.ini:17`, `Config/Android/AndroidScalability.ini:17` `r.SSR.Quality=0` at Low now repeat
  the project's own value (harmless).
- `Private/StarlingMurmuration.cpp` `lyud.Starlings.Legacy`: the placed actor "stands down" by default: a candidate
  for the dead-code thread.
