# Clouds

The weather engine (`ULyudWeatherSubsystem`, docs/weather.md) gives three cloud layers, low, middle and high. Each has a
genus, cover, base, top and density, and the engine adds lens clouds, shower cells, the wind aloft and what falls.
`ULyudCloudSubsystem` (`Source/.../Sky/LyudClouds.*`) draws them on `ALyudSky`'s materials. One shader handles every
genus: each genus becomes a handful of shape numbers, so a change of genus morphs over a few seconds instead of
popping.

## What is drawn where

- **Volumetric** (`M_LyudClouds`, ray-marched by the engine's volumetric cloud; `tools/sky/cloud_hlsl.py`
  `VOLUME_HLSL`): the low and the middle layer.
  - Cumulus: heaps with flat bases and rounded tops, in loose streets along the wind.
  - Cumulus congestus: towers.
  - Cumulonimbus: giant separate cells on a jittered grid, each a tower under an anvil that flares downwind at the
    top. Rain shafts hang under the cells.
  - Stratocumulus: a lumpy deck in rolls.
  - Stratus and nimbostratus: even decks; nimbostratus has a ragged base and rain shafts.
  - Scud (fractus, pannus) under a raining low deck: dark ragged shreds 50-600 m under the base, torn by the low
    wind and running faster than the deck (`LxE.w`; a few ALU per sample in that band, only while it rains; off at Low
    and Medium and on phones, `lyud.Clouds.Scud`). They keep only 30 % of the deck's glow (`DeckGlow` x the volume's
    `w`), so they show dark against the bright base. While no layer has scud (10 s after the last, and always where
    `lyud.Clouds.Scud` is 0) ALyudSky draws `MI_LyudClouds_NoScud`, M_LyudClouds with its `Scud` static switch off: the
    same clouds bit for bit (`tools/sky/scud_equiv.py`) without the scud code's registers in the view, the cloud
    shadow map and the sky capture; back to the full one the frame scud starts (`lyud.Clouds.ScudSwitch 0`: always the
    full one).
  - Altocumulus: small cloudlets in patches.
  - Altostratus: a thin sheet that shows a watery sun.
  - Lens clouds: smooth stacked saucers, fixed over the ground and long across the upper wind.
  - A lightning strike (`OnLightning`) lights the cloud round it from inside.
- **High clouds on the dome** (`M_LyudSky`, `HIGH_HLSL`): cirrus (fibres combed along the upper wind), cirrocumulus
  (grain in ripples) and cirrostratus (a veil with the 22-degree halo round the sun and Europa). They are lit through
  the atmosphere (`SkyAtmosphereLightIlluminance` at the layer) and veil the disks. They sit behind the volumetric
  clouds.

## The shape numbers (`ULyudCloudSubsystem::ShapeOf`)

| Number | What it does |
|---|---|
| cell km | size of one cloud |
| sheet | smooth deck (1) or heaps (0) |
| top rounding | how much the cover shrinks upward |
| anvil | turns on the cell path with an anvil (cumulonimbus) |
| erosion | billows on the tops, wisps at the base |
| stretch | elongation along the wind: streets, rolls |
| ragged base km | how far the base wanders down |
| cluster | isolated clumps instead of an even field |
| rain shafts | curtains under the base, scaled by the precipitation rate |
| darkness | how much sky light the bases lose |
| boil | how fast the shapes evolve |

The weather's density is how much light a deck lets through. Decks (St, Ns, Sc, As) therefore get their optical
depth from it, whatever their thickness. Each layer drifts with its own wind:

- the low layer with the wind a kilometre up (faster than at the ground, and veered);
- the middle layer between that and the upper wind;
- the high layer with the upper wind.

The volumetric slab is fitted round what is drawn, so the ray march spends its samples where the clouds are. With
nothing to draw, the volumetric clouds are off.

Under an overcast the direct sun goes as well. The cloud shadow map dims it pixel by pixel, but under a closed deck it
must be gone everywhere, so there are no crisp shadows in a snowfall or a steady rain. Each layer lets through
1 - cover x (1 - e^-tau along the sun), and that counts in proportion to how closed the decks are (sheet or anvil
clouds at 75-97 percent cover). `ALyudSky::SetOvercastSunScale` scales the sunlight, and `lyud.Clouds.Debug` prints it
as "sun". Broken heaps keep their own moving shadows and sunny gaps.

A closed deck also:

- glows from its underside with the diffuse light that gets through it (`DeckGlow`, ~1/(1 + 0.11 tau) per layer).
  `ALyudRainFx` lights the fog under it with the same light (`ULyudCloudSubsystem::GetSkyLightThrough`), so an
  overcast day is grey rather than black, and the deck and the haze over the sea horizon match;
- is traced out to where its base sinks under the earth's curve (sqrt(2 R h) + 45 km, up to 230 km), so no strip of
  open sky is left over the sea.

An altostratus is thin (vertical optical depth 0.3-1.5), so the sun shows through it as a dim washed-out disk.

## The day look: white-silver heaps on a clear blue

The star is a red dwarf: its light (`ALyudSky::SunColor`, a peach 1 / 0.83 / 0.68) lit the clouds cream-brown, and the
atmosphere, with little blue in that light to scatter, gave a dusk-like navy zenith (~1/8 of the horizon's
luminance), whose captured sky light left the shadowed sides a dark brown-grey. By day:

- **Silver**: `CloudSilver` (0.8, `lyud.Sky.CloudSilver`) of the star's warmth is taken off the light the clouds
  scatter (the sun's `CloudScatteredLuminanceScale`, luminance kept), fading out from 14 degrees of sun to 4, so
  sunrise and sunset clouds keep ULyudSunset's warm `CloudTint`.
- **Softer, luminous shadows**: the multiple-scattering octaves of `M_LyudClouds` raised (contribution 0.55 -> 0.7,
  occlusion 0.45 -> 0.35, eccentricity 0.6 -> 0.55; still two octaves, no extra cost).
- **The dome** (`M_LyudSky`, `sky_hlsl.py` `DAY_SKY_HLSL`): the atmosphere's luminance lifted (x(1 + `DaySkyLift`)
  at the zenith, a third of that at the horizon; `lyud.Sky.DaySkyLift`, 1.5) and paled by `DaySkyPale` (0.3) toward a
  clear blue, milky low down; gone below 3 degrees of sun. The sky light's capture takes `DaySkyCapture` (0.5) of the
  change, so the clouds' shadows and the land's ambient get a little bluer and brighter while the exposure (PR #117's
  tuning) barely moves.

`python3 tools/sky/day_look_view.py check | view out.png [sun deg]` compiles the dome's Custom nodes as C++ and draws
main's look beside this one (a cumulus heap ray-marched in the star's light, the dome's gradient as measured off an
in-game shot).

## A/B for the clouds' cost (all off by default)

PRs #128 and #129 took the VolumetricCloud view pass at the club door at night (Epic, M5 Max) from 14.3 to 23.5 ms.
These let the Mac find which part costs what, each without a rebuild between tests (`import_sky.py` makes them all):

- `lyud.Clouds.TestMaterial 1`: `MI_LyudClouds_OldMS`, M_LyudClouds with its `OldMS` switch on: the multiple
  scattering before #128 (contribution 0.55, occlusion 0.45, eccentricity 0.6) as scalar parameters wired into the
  VolumetricAdvancedMaterialOutput's pins; `lyud.Clouds.TestMSContribution` / `TestMSOcclusion` /
  `TestMSEccentricity` (>= 0) set each one alone. Off, the pins get constants equal to the node's own, which fold the
  same. Where the node has no such pins `import_sky.py` logs it and builds `M_LyudClouds_OldMS`, a whole material with
  the old constants, instead. No swap to `MI_LyudClouds_NoScud` while it is on (that draws #128's light).
- `lyud.Clouds.TestMaterial 2`: `MI_LyudClouds_NoGlowW` (`NoGlowW` on): the scud keeps the deck's whole glow (the
  volume's `w` = 1, the emissive without `* D.w`, as before #129); it differs only inside scud.
- `lyud.Clouds.ScudTex 1`: `MI_LyudClouds_ScudTex` (`Scud` and `ScudTex` on): the shreds' noise one fetch of the Shape
  volume (`cloud_hlsl.py` `SCUD_TEX`) instead of `K.Fbm2(qf, 2)`, the same size, mean and spread (`scud_equiv.py`'s
  stats: mean 0.500 / 0.500, variance 0.0255 / 0.0256, correlation at 0.5 units 0.570 / 0.573). It tiles every 2 km
  across the wind. `TestMaterial` wins over it.
- `lyud.Clouds.OvercastSampleScale 0.6` (1 = off): the view's and the sky capture's ray-march samples x0.6 while a
  closed low deck (cover > 0.95, sheet > 0.5) rains overhead (`ULyudCloudSubsystem` -> `ALyudSky::SetCloudOvercastRain`),
  set back when it is not; the shadow samples stay. Set only on a change.

Each test instance is made the first time its cvar asks and drawn once its shaders are complete (as
`MI_LyudClouds_NoScud`), the parameters copied over; with the cvar back at 0 the clouds return to `M_LyudClouds`.
Without scud, NoGlowW and ScudTex draw the same clouds as the instance without scud, bit for bit, so its swap stays on
(`python3 tools/sky/scud_equiv.py old_cloud_hlsl.py` proves all of it, the defaults text-identical to a1f6bf25a's).

## Console

- `lyud.Clouds.Preset <name|off>` forces a sky: clear, cu, cucon, cb, sc, st, ns, ac, as, lens, ci, cc, cs,
  warmfront, coldfront, showers.
- `lyud.Clouds.Cover` multiplies every layer's cover.
- `lyud.Clouds.Drift` scales the drift.
- `lyud.Clouds.Debug 1` prints the layers.
- `lyud.Weather.Preset` drives the clouds through the weather.

## Noise and the sunset tint

- **Noise.** The clouds use their own full-range 16-bit noise volumes, `VT_CloudShape` (128^3 Perlin-Worley) and
  `VT_CloudErosion` (32^3 Worley fbm). `tools/sky/cloud_noise.py` generates them (seeded) into
  `textures/sky/cloud_*.png`, and `import_sky.py` imports them uncompressed. The engine's volumes held one 8-bit
  channel in a narrow band; spread to full range in the shader, that showed as a coarse mottled grain, worst against
  a low sun. The new volumes are histogram-matched to what the shader saw from the old ones, so the tuning holds.
- **Sunset tint.** `ULyudSunset` gives `CloudAmbientTint`, the afterglow's hue, which comes in as the sun goes down.
  `ULyudCloudSubsystem` puts it on `M_LyudClouds`' `AmbientTint`, which multiplies the albedo. Backlit edges after
  sunset then take the evening's colour instead of staying cream; the direct light is tinted separately, through
  `CloudScatteredLuminanceScale`.

## Gotchas

- The engine's cloud noise volumes (`T_VolumeNoiseShape128`, `T_VolumeNoiseErosion32`) hold one channel packed into
  a narrow band (0.80..0.98 and 0.55..0.9). The shader spreads it to 0..1 (`S`, `Er`); without that, any cover turns
  into an overcast.
- A volume-domain material needs `used_with_volumetric_cloud`. Without it the cloud shaders are never compiled, and
  the renderer asserts on the fallback surface material.
- `ALyudSky` gives the clouds their material instance only once its shader map is complete. A still-compiling
  material falls back to the same assert.
- Features much thinner than the slab get skipped by the ray march, so lens clouds are kept about half a kilometre
  thick or more.
- The ray march stops `TracingMaxDistance` (60 km) from the eye. The shader fades the clouds out before that, so
  there is no hard arc in the sky.

## Checks

- `unreal/scripts/shoot_clouds.py` (offscreen) shoots every preset from the cliff's brow, toward the sun, at sunset,
  on a moonlit night and from above.
- `CLOUD_PERF=1` measures frame time with the clouds on and off under a few skies, in one process. 2026-10-29,
  offscreen 1600x900, two rounds:
  - cumulus, stratocumulus, nimbostratus and lens clouds cost about 0.2-1 ms;
  - cumulonimbus costs 2.5-4 ms;
  - a clear sky costs nothing (the clouds are off).
