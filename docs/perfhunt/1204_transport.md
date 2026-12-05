# Optimization pass 2026-12-04: transport, railway, city things, AtonOS

Branch `perf1204/transport`. Not built here (no Unreal in the cloud): read-checked only. Paths are relative to
`unreal/Lyudmilovsk/Source/Lyudmilovsk`.

## Fixes

| Where | What it removes | Risk | How to check in a run |
|---|---|---|---|
| Private/Transport/LyudTransport.cpp `Tick` (cabin loop), Public/Transport/LyudTransport.h `CabinSince` | 12 cabins x (actor move with ~15-25 attached components and colliders, door leaf, hum, lamp and widget tests) every frame. Now a cabin that is not the player's, is over 60 m away and was not drawn in the last 0.3 s is placed 10 times a second; with `lyud.Transport.CabinLodDistance` > 0 the seen ones beyond it 15 times a second. The network (`Net->Step`) still runs every frame, so the place is the timetable's. Usually 8-11 of 12 cabins are unseen. | low-medium: a cabin coming into view is up to 0.1 s behind for 1-2 frames (under 0.5 m, over 60 m away) | `stat game` with cabins behind the camera; look at a far cabin, turn away and back: no jump. Ride one: smooth as before. |
| Private/Transport/LyudCableway.cpp `ALyudCabin::Setup`, `lyud.Transport.PosterRes` | Memory: 24 poster render targets of 1600x900 (5.5 MB each, made when the player first comes near a cabin, never freed: up to ~130 MB). Low 0.5 (1.4 MB each), Medium 0.75, High and above 1. Read when the cabins are built. | low (the diagram lays out by its size) | `lyud.Transport.PosterRes 0.5` before the level loads: the posters in a cabin look the same, softer up close. |
| Private/Transport/LyudTransport.cpp `Tick`, `lyud.Transport.LightDistance` | The stations' own always-on shadowless point lamps (towers, decks, rooms, lobby pieces) had no draw distance. Low 150 m, Medium 300 m, High and above unlimited (0, as before). Applied live when the level changes. Spot beams of the lighthouse are left alone. | low | `lyud.Transport.LightDistance 150`, walk away from a station at night: its lamps fade out between 120 and 150 m. |
| Private/Transport/LyudCableway.cpp `Build` | Single meshes under 3 m radius (furniture, posters, sconces, lobby pieces, panes) had no cull distance: drawn (and shadowed) from across the town. Now 1000 radii, at least 150 m (2-3 px there), scaled by `r.ViewDistanceScale`. The log says how many. | low-medium: check for pop-in of small things on open decks from 150-300 m | Log line `Transport: N of M single meshes got a draw distance`; look at a station from 100 m and 400 m. |
| Private/Railway/LyudTrain.cpp `Place`, Public/Railway/LyudTrain.h `PlaceWait` | The shown train moved 3 cars x ~35 components every frame even behind the camera. Unseen for 0.3 s, nobody aboard, no gulls, over 150 m away: cars moved 10 times a second. Its run, doors, sounds and wake step every frame. | low | Stand in town with the train behind you, turn to it: it is where it should be. Ride it: as before. |
| Private/Transport/LyudStationFurnish.cpp `UpdateHallSound` | A `TActorIterator<ALyudCabin>` every frame; now the subsystem's own cabin list. | very low | Hall chime when a cabin comes in still plays. |
| Config/DefaultScalability.ini `[ViewDistanceQuality@*]` | The three knobs at all five levels: 200/150/0.5, 400/300/0.75, then 0/0/1. | - | `tools/check_scalability.py` on the Mac (needs the engine's ini). |

## Not sure it compiles (check first)

- LyudTransport.cpp: `TInlineComponentArray<UPointLightComponent*> Lamps(Cableway.Get())`; `L->MaxDrawDistance`, `L->MaxDistanceFadeRange`
  written directly (as World/LyudCityBuilding.cpp:662 does) then `MarkRenderStateDirty()`; `A->WasRecentlyRendered(0.3f)` on ALyudCabin
  (used the same way on bodies in LyudStationHall.cpp).
- LyudCableway.cpp `Build`: `TInlineComponentArray<UStaticMeshComponent*> Meshes(this)`, `Sm->Bounds.SphereRadius`, `Sm->SetCullDistance(...)`
  (as Letters/LyudLetters.cpp:121), `Sm->IsA<UInstancedStaticMeshComponent>()`.
- LyudCableway.cpp: a new file-level `static TAutoConsoleVariable<float> CVarTransportPosterRes` (include `HAL/IConsoleManager.h` added).
- LyudTrain.cpp `Place`: `WasRecentlyRendered(0.3f)` on the train actor; local `ViewCam`.
- LyudStationFurnish.cpp: new include `Transport/LyudTransport.h`, `Transport->GetCabinActors()`.

## Left open

- Widget render targets are never freed: once the player has been near every cabin there are 60 cabin targets (24 posters). The 24
  still posters are all the same picture: one shared render target (one hidden UWidgetComponent or a UTextureRenderTarget2D drawn with
  FWidgetRenderer, the posters as plain quads with a MID on it) would save 23 targets at every level. Needs a run to check the look.
- MIDs "+50-60 a minute": no code in this area makes MIDs after the build (every `UMaterialInstanceDynamic::Create` here is in a
  Build/Setup path or a keyed cache). What does make them at run time: (a) each UWidgetComponent makes a new MID when its scene proxy is
  made again, which `SetVisibility` on/off does (cabin widgets at 60 m / 300 m, station boards at 250 m, the club board at 60 m): a few a
  minute while cabins pass, freed by the next GC; (b) NPC bodies spawned and destroyed (cabin riders in DrawLifeRiders, hall churn every
  40-90 s, train gulls): their MIDs belong to ANpcBody / ABirdActor (other areas). Measure with `obj list class=MaterialInstanceDynamic`
  before and after `obj gc`: if the count falls back, it is churn, not a leak.
- Interiors of the town's buildings (meshes, lamps, visibility gate) are in World/LyudCityBuilding.cpp and World/LyudCityDress.cpp, not in
  City/: ULyudCityThings is points and logic only (no meshes, lights or actors besides a seat anchor and the pillow camera). Its pick is
  already throttled (PickEvery) and off outside the town's box.
- The cinema keeps one UMediaTexture and UMediaPlayer after the films (the player is closed in FreeRig; the texture keeps its last
  frame's size, ~4 MB). Could `FilmTexture->ReleaseResource()` in FreeRig and `UpdateResource()` on the next start; not done blind.
- ALyudTrain::UpdateLights (LyudTrain.cpp) sets 4 MID scalars a car and the lamps' intensity every frame while shown; cheap (the engine
  skips equal values after a lookup). Could be keyed on (sun altitude rounded, lead car).
- ALyudCableway::UpdateBoards calls SetVisibility/SetTickMode on every station board every frame (both return early when unchanged).
- `lyud.Transport.PosterRes` is read when the cabins are built: a level change in the menu takes effect on the next load.

## Gameplay bugs and dead code noticed

- LyudTrain.cpp `Place`: `const int32 Lead` in the wake block is computed and only `(void)`-ed (dead).
- LyudStationFurnish.cpp: `#include "EngineUtils.h"` is now unused there (left in place).
- Railway/LyudLevelCrossing.cpp:232 still looks at train 0 only (T14 of the earlier hunt, harmless while trains = 1).
