# Perf pass 2026-12-04: Sailing, Cruise, Fishing, Rounds, Bikes

Branch `perf1204/sailing`. Read-only review in the cloud (no engine build, no run): every change is small and checked by
reading. No model file (`*Model.h/.cpp`) was touched, so no sim suite compiles a changed file.
`tools/check_console_names.py`: 770 names, 0 duplicated. `tools/check_scalability.py` needs the engine's
BaseScalability.ini (not here); run against an empty one, the three new keys are set at all five levels.

## Fixes

| Where | What it removed | Risk | How to check in a run |
|---|---|---|---|
| `Private/Sailing/LyudSailingFleet.cpp` TickFleet, `LyudSailingSite.cpp` TickSite | The yacht school's kit (`/Game/Sailing`, 254 packages) was read synchronously: the fleet's meshes at 1.5 km from the slip, the boathouse and ~100 props at 400 m. Now `ULyudPrefetch::FolderReady` reads it in the background (from 1.5 km for the fleet, 800 m for the site) and the same build points wait for it. A loaded game with the boat out, or the hero within 250 m of the house, still builds at once. | low-medium | Walk or ride from the town to the yacht school: no hitch at ~1.5 km and ~400 m; log `SAIL fleet made`, `SAIL site built`. Load a save made inside the boathouse and one made aboard the dinghy: the hero stands or sits as before. |
| `Private/Sailing/LyudDinghyCrew.cpp` (BodyReady, CrewTick), `LyudSailLaunch.cpp` DriverTick | Each sailor's and the coach's body loaded its skeletal mesh synchronously in the frame the boat came within 280 m (up to ~20 sailors a session). Now waits for `ANpcBody::IsModelReady` like the town's other bodies, and lets the prefetch go after Setup. | low | `lyud.Sail.Fleet 22`, walk toward the fleet: crews appear a moment after the boats' LOD changes, no hitches. |
| `Private/Cruise/LyudCruiseScenery.cpp` Make / Tick, `Public/Cruise/LyudCruiseScenery.h` | The seascape's islands (near, far and lights meshes of every island) and the nine sounds aboard were loaded synchronously in the first frame of every level and kept for the whole game. Now read when the hero first comes within the stage ship's waters or aboard. | low | Start in the town: no `LyudCruiseSeascape: N pieces` line in the log until `lyud.Cruise.Board`; after boarding the islands, the hum and the bell are there. `lyud.Cruise.SceneryReport`. |
| `Private/Cruise/LyudMotorShip.cpp` Tick | The ship on the roads (a 62 m shadow caster, visible from the whole town in season) was moved every frame, which redraws the sun's shadow-map pages round her every frame. At anchor and more than 1 km from the camera (and not through a telescope: FOV > 40) she is now moved 10 times a second (steps of ~0.03 px). | low | From the promenade the ship swings to the wind as before; `stat game` ALyudMotorShip tick at 10 Hz; through a telescope or within 1 km every frame. |
| `LyudSailingFleet.cpp` cvar, `Config/DefaultScalability.ini` | `lyud.Sail.NearBoats` is now a scalability variable: 3 / 4 / 6 / 6 / 6 (ViewDistanceQuality). | low | `sg.ViewDistanceQuality 0`, `lyud.Sail.NearBoats` prints 3. |
| `Private/Cruise/LyudShipWake.cpp`, ini | New `lyud.Cruise.WakeFoam` (EffectsQuality 0.4 / 0.7 / 1 / 1 / 1): the share of foam and spray pieces the motor ship's wake makes (up to 900 + 300 translucent instances with a sea sample each sixth frame). | low | `sg.EffectsQuality 0` aboard under way: thinner wake; `lyud.Cruise.SceneryReport` wake foam count. |
| `Private/Cruise/LyudCruiseSeascape.cpp`, ini | New `lyud.Cruise.IslandShadowRange` (ShadowQuality 0 / 700 / 1500 / 1500 / 1500 m), was a constant 1500: islands move past the ship every frame, so a shadow-casting island redraws its shadow pages every frame. | low | `sg.ShadowQuality 0` near an island: no island shadow; High and over as before. |

## Not sure it compiles (check these first on the Mac)

- `LyudMotorShip.cpp`: `PCM->GetFOVAngle()` on a `const APlayerCameraManager*` (const in the engine; used non-const elsewhere here).
- `LyudDinghyCrew.cpp`: `ANpcBody::ReleaseModel(Boat, Model)` inside `LyudSailKit::SpawnBody` (static, `const UObject*`, `const FString&`).
- `LyudSailingFleet.cpp` / `LyudSailingSite.cpp`: new include `World/LyudPrefetch.h`; `ULyudPrefetch::FolderReady(this, TEXT("/Game/Sailing"))`.
- `LyudShipWake.cpp`: new include `HAL/IConsoleManager.h`; local `Many`.

## Left open

- `LyudDinghyBuild.cpp:432-436` (`Part`): every part of a dinghy casts shadows; `ApplyLod` (:809-816) turns only hull, main and mast off at Far. At Mid (60-250 m, up to ~20 boats) boom, sprit, rudder, tiller, board still cast. Proposed: small parts cast only at Near. Changes shadows slightly at Epic, so left for a decision.
- `LyudDinghy.cpp:882` (`Sounds`): up to nine attached loops per Near boat, 6 Near boats: up to 54 looping voices. Needs measuring; proposed: loops only for the hero's boat and the nearest two.
- `LyudShipWake.cpp:346` and `LyudDinghyBuild.cpp:538`: `BatchUpdateInstancesTransforms(..., bMarkRenderStateDirty = true)` every frame while foam lives (the components are out of Lumen, as the train's wake). Fine unless the Mac shows otherwise.
- `LyudCruiseScenery.cpp:139` (`Make`): the town's ship actor, the seascape actor and five nav lamps are still spawned in the first frame of every level, also out of season. Proposed: spawn when the cruise's phase first leaves `Laid`.
- `LyudCruiseSeascape.cpp` `Meshes` and `LyudDinghyBuild.cpp:64-103` rooted caches: once read, the islands' and the sailing kit's assets stay for the whole run (the kit is also held by ULyudPrefetch until the world ends). Proposed: `ULyudPrefetch::ReleaseFolder` and un-rooting when the hero has been far for some minutes; needs a Mac memory measurement first.
- `LyudCruiseScenery.cpp:444` (`HideWorld`): every 15 s aboard a `TActorIterator<AStaticMeshActor>` over the whole level with a name compare per actor. Proposed: collect the `SM_North_Far*` actors once.
- The stage ship herself is the city building of plot `P-SHIP` (not this area): check that her interior meshes and lamps are culled while the hero is in the town, 26 km away.
- `Config/IOS`, `Config/Android`: the three new keys take the project's values by level; no phone-specific values were set.
- `docs/graphics.md` lists the game's knobs in the levels: the three new ones are not added there (other threads edit that file tonight).

## Gameplay bugs and dead code noticed (not fixed)

- `Content/Cruise` holds only `cruise.json` and `seascape.json`, and `Content/Audio/Ship` does not exist: no seascape meshes and no ship sounds are in the repository, so a cruise has no islands and is silent until `unreal/scripts/import_cruise.sh` has been run and its output committed.
- `LyudMotorShip.cpp:257-266`: while the stage building is missing, `Dress` iterates every `ALyudCityBuilding` every 3 s for ever (the stand-in hull is drawn).
- `LyudCruiseScenery.cpp:166-175`: with `lyud.Cruise.Scenery 0` `ReleaseSea()` runs every frame.
- `Public/Cruise/LyudCruiseScenery.h:71` `GetSeascape()`: no callers.
- Unused parameters kept quiet with `(void)`: `LyudCruiseSeascape.cpp:552` (DeltaSeconds), `LyudCruiseScenery.cpp` UpdateGulls (View), UpdateColony (DeltaTime), OnCityAct (Line), `LyudSailingSite.cpp` BuildStandIn (House).

## Reviewed and left as they are

Sailing: ULyudSailing ticks nothing beyond a 2 s clock look and a 0.5 s site look while the hero is over 1.5 km away;
boats step at 3 LODs (every frame / 15 Hz / 10 Hz on the polar), parked boats and the site are hidden beyond 460 m,
moving parts are out of Lumen and distance fields, the site's lamps cast no shadows. Rounds, Bikes, Fishing and the row
boat: prompts are already built only on change, the boat lies still beyond 150 m, nothing new found.
