# Rain and fog on screen

What the weather looks like around the player: drops, splashes, wet ground and puddles, rings on the sea, haze and
fog, and the rain's sound on water and thin roofs. The weather itself (when it rains, how hard, the mist) is the
weather engine's; this is only how it is drawn and heard. Snow on the ground is the winter effects'.

Code: `Source/Lyudmilovsk/{Public,Private}/Weather/LyudRainFog.*`. Materials: `unreal/scripts/make_rainfog_materials.py`
with the HLSL in `tools/rainfog/rain_hlsl.py`. Test: `unreal/scripts/test_rainfog.sh`.

## Pieces

| Piece | How | Cost |
|---|---|---|
| Drops | one mesh of 24,000 quads (built at BeginPlay); the vertex shader places each streak in a 22 x 22 x 15 m box around the camera, wrapped in world space so drops stay put as you walk; slanted by the wind, stretched by speed, a camera-facing ribbon at least a pixel wide (fainter when thinner). Light rain shows fewer streaks; drizzle shows many fine slow ones. Unlit translucent, drawn after motion blur so TSR does not smear it. | 1 draw, ~48k triangles, small overdraw |
| Splashes | 3,000 quads, each a ring born again every ~0.45 s at a new place within 12 m, laid on the roof map's height | 1 draw |
| Roof map | 64 x 64 cells of 1.5 m around the camera (96 m): a downward trace per cell gives the topmost surface the rain meets (pawns ignored) and whether it is the sea; 256 traces a frame, edges first as the camera moves | ~0.1 ms CPU |
| Wet ground | one deferred (DBuffer) decal over the roof map: darker and much smoother where the sky rains on it (not under roofs, not in the club): a dark grey at a high opacity rather than black at a low one, since one opacity blends colour, roughness and normal (a mid ground darkens to ~0.45 as before, its roughness drops to ~0.34 on the flat from ~0.45; `rain_hlsl.py` `WET_LIB`); puddles by noise on flat ground outside the grass meadows (AProceduralGrass patches soak it up: wet, no standing water) with a soaked dark rim, their water level (normal straight up, not the terrain facet's) and nearly a mirror (roughness 0.02 in the middle), so Lumen / SSR reflect the sky, the houses and the lamps in them, with rain rings while it rains. `lyud.Rain.Sheen` (1; M_WetGround's `Wet.w`) 0 lays the soaked ground as before (black at a low opacity, roughness ~0.45), the puddles kept | one decal pass (a few ALU more); in a steady rain the soaked flat ground's ~0.34 is under Lumen's 0.4 tracing limit, so Lumen traces reflections for most of the ground within ~48 m (High / Epic / Cinematic, where Lumen reflects): `lyud.Rain.Sheen` 0 keeps that to the puddles |
| Sea rings | `M_LyudSea` adds rain rings to the waves' normal (`MPC_LyudWeather.Rain`) | a few ALU in the water |
| Fog | the level's `ExponentialHeightFog`: haze from the visibility (Koschmieder, density = 39.12 / visibility m), a second layer lying on the sea level, as deep as the weather's fog top (sea fog fills the sea and the valley under the upland), coloured by the sky's light; over ALyudSky's star dome too, so the horizon sinks into it (the star is drawn behind it with its own transmittance, docs/sun.md) | free |
| Sound | the soundscape's rain bed: more bubble plips and a brighter hiss when the listener is at the waterline or in the sea; drumming on a cabin's or a canopy's roof with open sky around | in the DSP |

Indoors is decided by the roof map: the share of cells within 12 m whose top is below the eye ("open sky"). In the
club and the tunnels it is 0, so no rain is drawn and the level's own fog comes back; in a cable-car cabin or the
train under the sky, the cells around are open, so the fog stays and the rain falls outside the windows only.

## Checks offline

`python3 tools/rainfog/rain_view.py check` compiles the wet decal, the drops, the splashes, the sea's rings and the
clouds' volume (with the scud) as C++ (tools/hlslcxx); `puddles out.png` draws main's wet ground beside this one,
`scud out.png` a raining nimbostratus from the beach without and with the scud.

## Weather input

`ULyudRainFogSubsystem::ReadWeather()` is the only place that reads the weather (`FLyudRainFogWeather`: rain mm/h
without the snow's share, drizzle 0..1, wet, cloud, visibility, fog layer's visibility, top and floor, wind).
It maps `ULyudWeatherSubsystem::GetState()` (docs/weather.md): drizzle and freezing drizzle draw as drizzle, the
engine's visibility becomes the fog layer's when there is a fog (the air above it is clearer), the fog's depth comes
from `FogTopM` or by its type (radiation 15 m, steam 12 m, sea fog 80 m, frontal mist 300 m). Presets
(`lyud.Weather.Preset drizzle|rain|downpour|fog|seafog`) are the quickest way to look at them.

## Measured

Offscreen 1600x900 at the club's door in a 14 mm/h downpour with wet ground, one process (perf_on / perf_off /
perf_on2): 39.0-39.6 ms frame with the effects against 38.7 ms without, i.e. ~0.5 ms, within the Mac's noise.

## Console

- `lyud.Rain.Fx 0|1`, `lyud.Fog.Fx 0|1`: the effects off/on (A/B in one process).
- `lyud.Rain.Debug 1`: the state on screen.
- Forcing: `lyud.Weather.Rain`, `lyud.Weather.Fog`, `lyud.Weather.Wet`, `lyud.Weather.FogTop`, `lyud.Fog.Scale`.

## Building

```
UnrealEditor-Cmd <uproject> -run=pythonscript -script=unreal/scripts/make_rainfog_materials.py -unattended
UnrealEditor-Cmd <uproject> -run=pythonscript -script=unreal/scripts/make_sea_materials.py -unattended
```

`/Game/Weather` must be cooked in a packaged build (materials are loaded by path at BeginPlay).

## The haze at dawn and dusk (2026-12-22)

The height fog's inscatter was one blue-grey (grey in the wet) times the sky's light at every hour, so a clear orange
or pink sunset sank at the horizon into a cold grey band and a dawn sea fog stayed grey under a golden sky. While the
day's sunset look holds (`ULyudSunset`, its `Weight`: the sun within ~-9..11 degrees), `ALyudRainFx::DuskHue` tints it
with the light that lights the haze: the low sun's (`FLyudSunsetLook::LightTint`) while it is up, the afterglow's
(`CloudAmbientTint`) from -1 to -6 degrees, fading by -8 (the deep twilight's haze is the blue sky's). Hue only
(`Private/Weather/FogHue.h`, pure: luminance kept at 1, no channel over 1.6x), at most 75% toward it, muted to a
quarter under a deck or in thick fog. Nights and the club (weight 0, the level's own fog) are untouched. Check:
`tools/sky/foghue/run.sh out.ppm` (every kind of sunset; luminance kept, no jumps, neutral outside the band).
