# Winter

The weather engine (docs/weather.md) says how much snow lies on open level ground, how fast it falls and how much of
the sea is frozen. Winter says **where**: drifts, cleared paths, the open strip along the shore, snow on roofs and
trees. Everything is driven by `ULyudWinterSubsystem` (`Public/Winter/LyudWinter.h`); the rules are plain C++ in
`Private/Winter/SnowModel.*` and run outside the engine with `tools/winter/run.sh test`.

## Snow on the ground

1. **Cover** (2 m). When winter first comes (any snow or ice), the subsystem traces the whole landscape top-down, a few
   hundred rows a frame (`lyud.Winter.TraceMs`: 6 ms from High on, 4 at Medium, 3 at Low; docs/graphics.md): the ground (the landscape, or a `LyudSeaBed`
   component) and the highest visible thing over it. Over 1.8 m is a roof (no snow under it); lone roofs (lamp posts,
   trunks) are dropped; roof edges are traced again at 1 m. Forest tiles (`AProceduralForest`) are marked.
2. **Shelter** (Winstral's Sx): for each of 8 winds, the steepest rise of the ground and what stands on it within
   100 m upwind. Positive = sheltered (lee of a house or a hill, a forest edge, the cliff's brow), negative = exposed.
   A tall wall 2-4 m downwind scoops the snow away at its windward foot.
3. **Drift factor**: the shelter weighed by this winter's drifting winds (their snow-carrying power, ~(u-5 m/s)^3,
   while the snow is loose: integrated from the weather's history since 1 September), blurred, normalised to a mean
   of 1 (snow moved, not made), blended in by how far the drifting has got (`Drift` 0..1). Steep slopes shed it,
   forest floors keep 72%.
4. **Field** (1 m): level depth x factor, none under roofs; paths cut out (below). Capped by place (Dima,
   2026-10-29): the town (within ~50 m of a roof, fading out by ~110 m) keeps at most ~15 cm so people walk freely;
   the wild up to 1.5 m, the forest keeping 2.2x what falls (no wind takes it, the sun reaches it less) with the
   deepest drifts in its lee. Right at a wall's foot (the 2 m cell next to a house, a shed, a kiosk, fading out by
   ~4 m: off the pavements, which are paths and cut anyway) the lee drift may pile up to `MaxWallM` (60 cm) even in
   town: the drifts that visibly grow against the houses as a windy winter goes on (`FCover::RoofDist`, the distance
   to the nearest roof in 0.5 m steps, gives both the town's cap and the wall's).
5. **Melt-out** (the spring, and any thaw that eats a pack): the weather's level falls evenly, but the snow does not
   go evenly. `FSnowInputs::MeltOut` = 1 - level / this pack's peak (the subsystem keeps the peak; fresh snow on a
   half-melted pack brings it back down toward the level). Every 2 m cell has the point of the melt where it goes
   bare: early on south-facing slopes and open sunny ground, late in the shade of houses and hills (the horizon to
   the south: the basis's Sx toward the south), under the forest and in deep drifts, patchy (a 6 m noise); folded
   into the factor (recomputed on a worker every 2% of the melt), so the depth always goes smoothly to nothing as the
   level does. The berms melt with the pack. The decal bares roofs, rails and benches at ~35-60% of the melt (a warm
   roof, a sun-warmed rail) the same way (MPC `Spring.x`). `tools/winter/run.sh test` checks: the south slope bares
   before the north, the forest keeps it, patches at 60%, no cell jumps in a 2% step, nothing left at 2%.

The field goes to `/Game/Winter/RT_SnowDepth`; `M_Ground` lifts the landscape by it (world position offset; the
landscape's collision stays at the ground, so the player wades: deep snow off the paths slows them to 42%).
One deferred decal over the whole map (`M_SnowDecal`) whitens the ground by the field (normals from the field's slope,
thin snow in patches) and every upward face under the open sky by the level snow: roofs, benches, rails, kiosk tops.
Under the ground (the club, the tunnel) and under a roof it does nothing; people, animals, birds, plants, the sea
and the ice don't take it.

## Footprints (deformable snow)

No zone round the player: the ground's own snow is the surface everywhere, and the fine surface (`ALyudSnowNear`,
8 cm cells over 30 m, `M_SnowNear`) is drawn only round the prints, shaped exactly like the landscape's own snow there
(the same 1 m vertices, the ground + the field's depth sampled at them, the same two triangles a quad) 1 cm over it,
the prints pressed in. Under the prints the landscape's vertices sink (ALyudSnowNear marks them: the deepest print
within 60 cm, `RT_NearGround` G on the landscape's own grid; M_Ground reads it), and the fine surface covers every
quad with a sunk corner. Both take the map's snow decal, so they look the same; the prints' walls get their normal
from the trail itself (`RT_SnowTrail`, 2.5 cm, a world-locked toroidal window), so no triangles show. Prints are soft
bowls stamped by stride (the player, the people's bodies, cats and dogs), deep snow ploughs a trench; fresh snow
fills them (~5 cm hides one). No shadow of its own (a moving WPO mesh would redraw the virtual shadow map).
Two-sided: an eye low in a deep drift sees the snow's underside, not a thin sheet. What the snow lies on: the
landscape, or a wide even surface over it (paving under 60 cm that lifts most neighbours alike), never a lone thing.

## Snowfall

`ALyudSnowFx`: 40k flakes in a 22 x 22 x 12 m box round the camera (`M_SnowFlakes`: a quad per flake, the fall
~1 m/s, the wind's drift, a sway, wrapped round the camera in the world position offset; ~2 cm, far ones kept a pixel
and fainter; none under a roof or below the snow's surface), as many as the weather's snowfall asks, lit as
translucency by the scene (warm under the lamps). Hidden indoors and underground.

How far the air has carried the flakes and how far they have fallen are integrated on the CPU (`Drift`, wrapped at
20 boxes; every flake's own speed is a twentieth step, so the wraps never show) and the wind they feel eases over
~1 s: before, the material moved them by wind x time, so a change of the wind by a hair, or of the fall's speed
between kinds of snowfall, jumped every flake by metres. The wind is the mean wind times the gust passing the camera
(`GetGustAhead`), so the snow surges and slackens with the gusts, and swirls in eddies (a world-space field, so
neighbouring flakes turn together; stronger the gustier and the harder it blows; the low sheet is tossed up too).
Each flake is drawn stretched along its motion across the view by what it covers in ~1/45 s: a blizzard's flakes fly
by as streaks, a calm snow's drift down as flecks (`Air`: the wind, the gustiness, the fall's speed).

**Spindrift**: in a wind that lifts the snow (the weather's `BlowingSnow`, or a blizzard), wisps of snow snake over the
ground's snow along the wind in the snow decal (MPC `Blow`: amount, downwind, the flow's phase; two layers of stretched
meandering noise slid downwind at about half the wind's speed and cross-faded over 24 m, so it never jumps), bright
and matt, smoothing over the footprints, together with the flakes' low sheet streaming a metre or two over it.
None in a thaw. The whiteout's haze is a pale cold blue, bluer at dusk (LyudRainFog.cpp; its white tint had its
smoothstep's edges reversed and went on in clear air, off in the whiteout). The rain's splashes, rings and
puddles are off on snow-covered ground (`ULyudRainFogSubsystem` asks `SnowOnGround`).

### Kinds of snowfall

Blended, never switched (ULyudWinterSubsystem::StepFlakes, `SnowfallKind` in the debug line): calm light snow (wind
under ~3 m/s, under ~1 cm/h) = big flakes drifting slowly down and swaying; light, moderate, heavy = more and smaller;
a blizzard (wind over ~10 m/s with falling or blowing snow) = small fast driven flakes and a sheet of snow streaming a
metre or two over the ground, the air a whiteout. The weather engine's `WindSnow` (WeatherModel.cpp) adds
`BlowingSnow` (fresh dry snow lifted by a wind over ~7 m/s) and the gale's driven snow to the visibility (down to
~10 m); the haze goes that thick and white in snow (LyudRainFog.cpp). Presets (F7 and `lyud.Weather.Preset`):
`lightsnow`, `snow`, `heavysnow`, `blizzard`.

## Winter low water

The sea goes down smoothly by `lyud.Winter.LowWater` (70 cm) from 20 November to 5 January and back by mid April
(`ALyudSea::SetLevelOffset`: the surface, the water volume and the shader's level follow, the bed's depth map is read
again): the island railway's rails (30 cm under high water) stand dry, the ice comes right up to the bank's slopes
(the bank is no shore for the ice), open water stays only along the coast and round the island.
`lyud.Winter.LowWaterNow 0..1` forces it.

## Paths and shovelling

The walk grid's paved cells (`Content/AnimalsData/animal_world.bin`), the town's walkways
(`Content/City/winter_walks.json`, `tools/winter/winter_walks.py`) and a 1.4 m way from every doorstep are the
paths, cut into ~12 m patches. The walk grid still holds the old flat town's street grid (its wide cells keep their
snow), so the terraced town's ways come from winter_walks (round 14): a swept way down the promenade's broad walk and
one along the arcade, linked at every stair and sea step; Sun Square's ring round the fountain and its cross (the
granite sun shows where it is swept, the rest of the square keeps its snow); the axis across T1..T4 between its lamps;
the lanes' footways along the flats' doors on W2..W5; the park's paths. Rerun `python3 tools/winter/winter_walks.py`
after the plan, the promenade, the square or the park change (`--check` tells). Fresh snow lies on them; residents clear them with a snow pusher (activity `shovel` in
`activities.json`: free time, daylight, ages 15-76, "active" temper): the people's life asks the winter for dirty
stretches near the camera (`SnowJobs`), takes one (`ClaimPatch`), pushes along it at 0.36 m/s
(`SetPatchProgress` sweeps it clear as they go), then the next nearby. The snow goes into berms beside the path.
Patches far from the camera are cleared by somebody unseen some hours after the snow began to lie
(`lyud.Winter.AutoClearHours`). The clip `A_Human_Push`: `blender/humans/push_clip.py` (UAL `Push_Loop`'s legs and
lean, the arms by IK onto the pusher's bar); the pusher is three basic shapes placed between the hands each frame.

## Trees and grass

`M_PlantLeaf` and `M_PlantNeedle` whiten their upper sides by `MPC_LyudWinter.SnowB.x` (snow on the branches:
fresh snow sticks, wind and thaw shake it off in a day or two); `M_PlantBark` takes the larger of its own `Snow` and
that; `AProceduralPlant`/`AProceduralVine`/`AProceduralGrass` ask `ULyudWinterSubsystem::SnowOnBranches` /
`SnowOnGround` instead of the calendar's guess where the winter runs.

The forest floor's shrubs, litter and debris (`AForestFloor`, [forest_floor.md](forest_floor.md)) are not drawn where the
snow is deeper than they stand, and are whitened on top where they stick out.

## Sea ice

`ALyudSeaIce`: a flat sheet at the still water (`ALyudSea::SeaLevel()`, so it rides the tide and the surge) +
freeboard. `M_SeaIce` masks it by the distance from water shallower than 0.4 m (the shore at this tide, the railway's
bank, the island; a 3 m exact distance transform redone when the water moves 10 cm): open water for 10 m +- 3 m
(ragged), pancakes for 4 m, then solid ice. Floes and leads only at the freeze's start and its break-up: from ~60%
of the weather's cover the open sea is shut. Snow lies on it in streaks. The waves die under it (`ALyudSea::WindScale`). Where it is
solid and >= 8 cm thick, box tiles round the player hold them.

## Winter evenings

The blue hour over snow (the sun 2 to 10 degrees down, `ULyudGradeSubsystem::BlueHour`, stronger with snow on the
ground): the grade pulls the blue and the orange apart a little further (shadows and middle tones bluer, the lamps'
highlights warmer and more saturated), gone by full night, so nights stay as they were. The town's windows: a third of
the flats are home from 14:30, so a December dusk at four has its windows lit (the rest come home 16:30..19:30 as
before), and every pane glows up to 1.7x its own intensity in the twilight (the sky still bright, the eye not yet
adapted: a lit window reads warm against it), back to 1x by full night (`ALyudCityWindows::GlowBoost`, set on the five
tints' materials only when it moves by 2%). The street lamps' light is the lamp heads' own warm orange.

## Console

`lyud.Winter 0` off. `lyud.Winter.Snow / Snowfall / Drift / DriftFrom / Age / Canopy / MeltOut / Ice / IceCm` force a
value (negative = the weather's); F7 Weather has "Spring melt" (MeltOut 0.6). `lyud.Winter.Debug 1` on screen, `lyud.Winter.Report` to the log.

## Building and checking

- `tools/winter/run.sh test` the model's checks (lee drifts, scoured tops, mean = level, paths, berms, the strip
  following the tide, the lead along the bank); `perf` timings on a map-sized grid; `images` PGMs.
- `tools/peoplesim/run.sh test` includes the shovelling checks.
- `unreal/scripts/make_winter_materials.py` (headless) builds `/Game/Winter` and patches `M_Ground` and the plant
  materials. `import_terrain.py` adds the lift when it rebuilds the ground.
- `unreal/scripts/test_winter.sh` offscreen: 35 cm drifted snow and 25 cm sea ice forced, WINTERTEST lines and shots.
