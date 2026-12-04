# Optimization pass 2026-12-04: spacecraft, kites, wind, sky, festivals, North, Topi, South

Branch `perf1204/space`. Area: `Private|Public/{Spacecraft,Kite,Weather,Europa,Sky,Festival,North,Topi,South}` (~36k lines),
read in full for ticks, traces, lights, render state churn, caches and scalability. Not built here (no Unreal in the cloud):
every change is small and checked by reading; `tools/windsim` covers the one model change. Paths below are relative to
`unreal/Lyudmilovsk/Source/Lyudmilovsk/`.

## Fixes

| # | where | what cost it removed | risk | how to check in a run |
|---|---|---|---|---|
| 1 | `Private/Kite/LyudKite.cpp:466-479, 927` (+ `Public/Birds/BirdLife.h:102-104`, a 3-line accessor outside the area) | The kites kept a table of every tree's crown of their own (`static FBirdPerches`): at the first kite more than 2.5 m up near the camera it walked every tree of every forest (the forests hold ~100k trees) on the game thread, a one-off hitch, and kept ~130 bytes a tree a second time (some 10+ MB). Now `InCrown` asks the bird life's table (same trees, read only); its own only while the birds are off. | low | A child's kite goes up on the beach: no hitch at that moment (Insights: no `FBirdPerches::BuildCrowns` under `ULyudKiteFlying::Tick`); `lyud.Kite.Test` kites still catch in the promenade's trees. |
| 2 | `Private/Weather/LyudRainFog.cpp:489-493` | The rain's roof map re-traced 64 cells every frame in all weather (each a 180 m visibility trace, up to 4 tries): ~3800 traces a second at 60 fps for a map that only the open-sky share reads while it is dry. Dry (no drops, no wet ground shown): 16 a frame. Cells the camera's moves bring in are traced at once as before; in rain or on wet ground nothing changes. | low | Dry weather: `stat game` / Insights `ALyudRainFx::Tick` falls to about a quarter. Walk indoors and out: the ambience and the fog still follow (open sky). Rain (`lyud.Weather.Rain 6`): drops stop under roofs as before. |
| 3 | `Config/DefaultScalability.ini`, `Private/Weather/LyudRainFog.cpp:37-38, 566-567, 584, 593`, `Private/Kite/LyudKite.cpp:41`, `docs/graphics.md` | Four knobs follow the graphics level (all five levels set; High, Epic, Cinematic keep today's values). New `lyud.Rain.Density` (share of rain streaks and splashes drawn: 0.5 / 0.75 / 1). `lyud.Kite.Town` (was not a scalability variable: 6 / 9 / 12 townsfolk's kites, each a flight model, a sweep and two instance batches a frame). `lyud.Flight.Detail` and `lyud.North.Range` carried `ECVF_Scalability` already but no level set them: 0 / 0.5 / 1 (the planet's fine layers and air shell through the portholes) and 200 / 250 / 300 m (fumaroles and the camp fire awake). | low at High and above (same values); Low and Medium change by design | `tools/check_scalability.py` on the Mac (here it ran against a stub engine file: the four keys are set at @0..@Cine, flags found). `scalability 0`, then `lyud.Rain.Density`, `lyud.Kite.Town`, `lyud.Flight.Detail`, `lyud.North.Range` in the console show 0.5, 6, 0, 200. Look at the planet through the porthole at Low once (Detail 0 was never a level's value before). |
| 4 | `Private/Weather/WindField.cpp:367-376`, `WindField.h:111-113`, `Private/Weather/LyudWind.cpp:416-417` | `GetWindAt` worked the gust noise out twice for one point (its own `GustAt`, then again inside `LocalWindAt`): ~0.4 us a call less (birds' air, the festival's twelve kites every frame, sails, the cable car, the soundscape). | none (same numbers) | `tools/windsim/run.sh`: 134 passed, output identical before and after but for the timing lines. |

Measured here (clang -O2, x86): `GustAt` ~0.4 us, `LocalWindAt` with the relief ~1.2 us, `ShiftAt` 2.3-5 us (once a frame in `State()`).
So the local wind is cheap for its callers as they are: the hero's kite asks once a frame, the town's kites and caught
kites 10 and 5 times a second, windsocks at their sample step (far ones every `TellFarStepS`), the North twice a second.

## Checked and clean (no change needed)

- Spacecraft (`LyudSpaceflight.cpp`, `LyudSpacecraftCabin.cpp`): asleep unless the hero is on Europa, in the airlock, aboard,
  flying or the capsule floats (`SetActive`, `Unbuild`, prefetch folders released); the afloat capsule goes after
  `GoneSeconds` far or the next day; MID writes only on change; lamps without shadows, with radii; no scene captures.
- Kites: rope and tail are instance batches with no render-state dirty, out of Lumen and distance fields; ground trace
  every 0.15 s; the town scan twice a second; prompts built twice a second; pooled actors.
- Windsocks: no actor tick, the subsystem steps near ones every frame and far ones on a slow clock, hidden beyond `TellFarCm`.
- Wind relief grid: read once over frames under `lyud.Wind.ReliefBudgetMs`; two float arrays.
- No scene captures or render targets anywhere in the area (the telescope is a camera and a Slate view; it ticks only while looked through).
- Sun glare, clouds, grade, rare sky, sunset, Topi (chunks built on workers, idle ones dropped), lighthouse, North things
  (sleepers), festival actors (tick only in their phase; movers `Lightweight`), Europa site and airlock: as the earlier hunts left them.

## Not sure it compiles (check these first on the Mac)

- `Public/Birds/BirdLife.h:104` `FBirdPerches* GetPerches() const { return Perches.Get(); }`: `Perches` is a
  `TSharedPtr<FBirdPerches>` of a forward-declared class declared further down the same class; `Get()` on it needs no
  complete type, but this is the one line outside what I could prove by an existing use.
- `Private/Kite/LyudKite.cpp:7` now includes `Birds/BirdLife.h` (as `BirdTame.cpp`, `LyudPhoto.cpp` do).
- `LyudRainFog.cpp`: new locals `bDryNow`, `Refresh`, `Share` (none is a member's name: `-Wshadow` clean by grep).

## Left open

| where | what | proposed |
|---|---|---|
| `Private/Birds/BirdPerches.cpp:37-98`; owners `BirdLife.cpp:252`, `BirdNests.cpp:85`, `BirdPawn.cpp:112` | Each owner still builds and keeps its own crowns table (every tree of every forest: a walk of ~100k trees and ~130 bytes each, three times). | One table a world shared by all owners (the per-bird state and branch cache stay per owner). Birds' area. |
| `Private/Weather/LyudRainFog.cpp:644-654` | Seven fog setters every frame outdoors; the inscatter colour follows the sun's light, which moves every frame, so the height fog's render state is re-created every frame. | The relative 0.2% test SKY-3 used for the sky's Mie, against the last value applied. Small; measure first. |
| `Private/Weather/LyudWind.cpp:286-361` | `State()` runs for every wind query (calendar read, date split, four cvars); `ShiftAt` walks two sign-change scans a frame only to fill `NextTurnMinutes` and the phase. | Cache by `GFrameCounter`; work out the turn scan only when `GetShift()` is asked. ~3-10 us a frame: low priority. |
| `Private/Kite/LyudKite.cpp:905-934, 2031-2100` | A town kite 300 m away runs its full model and a sphere sweep every frame, as a near one does. | Sweep every other frame beyond ~100 m from the last swept point. Needs a look on the Mac that far kites still catch. |
| `Private/Kite/LyudKite.cpp:505`, `Private/Weather/LyudWindsock.cpp:285` | Kite sails and windsock bands cast shadows and move every frame (virtual shadow map pages redrawn under them). | Measure with `r.Shadow.Virtual.Cache.ShowStats`; if it shows, no shadow beyond ~60 m or at Low. |
| `Private/Festival/LyudFestivalTown.cpp:696` | The poplar fluff is 4200 quads with no level knob (three weeks of June). | Scale `Amount` by a scalability variable. |
| `Private/Festival/LyudFestival.cpp:3105-3243` | 50-70 lanterns are separate components moved one by one a frame (F5 of the earlier hunt, the cheap half was done). | One instanced mesh, batch update. Festival nights only. |
| `Config/IOS`, `Config/Android` | The new knobs take the desktop levels' values on phones (nothing set there). | Lower them in the phone files once a phone runs. |
| `Config/DefaultScalability.ini` | `tools/check_scalability.py` could not read the engine's `BaseScalability.ini` here. | Run it on the Mac after the merge (other threads edit the same file tonight). |

## Gameplay bugs and dead code noticed (not touched)

- `Private/Kite/LyudKite.cpp:588-600` `ALyudKite::Repaint`: paints the sail by the diamond's or the box's slot list whatever the
  shape, the tail by the bow's and the hand piece by the reel's: a pooled delta, stunt kite or dragon taken for another
  child gets colours on the wrong slots (the dragon's ribbon's second band and eyes, the delta's keel).
- `Private/Birds/BirdPerches.cpp:32-44`: the crowns table is built once a world and never again: trees that become live
  plants or are planted later are not in it (a kite flies through them; a bird finds no perch there).
- Dead: `ALyudRainFx::RoofHeightAt` (`LyudRainFog.cpp:357`, no caller), `ALyudWindTell::GetShownFromDegrees` used only by its
  own report, `ULyudKiteFlying::OnWorldBeginPlay` and `ULyudWindSubsystem::Initialize` (empty overrides).
