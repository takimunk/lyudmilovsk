# Under the water

The Baltic off the club's beach as a diver sees it: a shelving sand bed that drops off past the tidal flat to ~15 m,
moraine reefs and boulder fields, eelgrass meadows, wrack and red weed on the stones, currents that lean the weed and
carry the motes, and sixteen kinds of fish that live by habitat, month and light. Swimming and the air are the swim
thread's (`ULyudSwimComponent`); this is what there is to see.

## The bed (`tools/world_map.py`, `TerrainGen.cpp`)

- **Depth**: past the tidal flat's knee the old 6% bed no longer stops at 9 m: it keeps falling, ever more gently, to
  `OPEN_BED` (-14.8 m under the datum): 11 m some 30 m past the knee, ~14 m 120 m on. `tools/railway.py` takes its bed past
  the map from `OPEN_BED` too.
- **Detail** (`LyudTerrain::SeabedDetail`, plain C++, on the landscape like the land's): wave ripples ~5 m apart along
  the shore on the sand 2-9 m deep; sand waves ~32 m apart across the longshore current from 10 m (a long gentle stoss,
  a steep lee to the north); moraine reefs past the drop-off: shore-parallel ridges of the till 1-3 m high in stretches
  of the coast, lumpy with boulders and their gaps; boulder and cobble fields in patches from 4 m; silt in the deep
  hollows. Reef crests stay over 2 m under the lowest spring water.
- **Layers**: stones as the Dirt layer (gravel), silt as Mud, sand elsewhere.
- **Mask**: `ULyudTerrainMask::GetSeaStone` (0..1 stone cover, 2 m cells), written by the terrain build. The seabed life and
  the fish read it; an older mask without the channel falls back to noise.
- **Kept plain**: `tools/terrain.py sea_keep` keeps the bed plain sand along the railway's bank (±22 m of its line) and round
  the Europa hatch's spot.

`tools/underwater/run.sh bed` writes fresh terrain inputs to `Saved/Underwater/bed`, runs the generator outside the engine
and draws the bed (`bed_depth.png` shaded relief, `bed_stone.png` the stones). The landscape only changes with a ground
rebuild (`unreal/scripts/build_scene01.sh`).

## The Europa hatch's spot

**Map (573.0, 100.0)**, Unreal **(57300, 10790)** cm (`world_map.EUROPA_HATCH`): plain sand on the outer slope off the club's
beach, 11 m under the datum (bed at map Z -54.0, Unreal -5400 cm), so 6.5 m deep at the lowest spring water and 9 m at
neaps' low. It lies between the railway's bank (y -60) and the next tidal channel north (y ~270); the nearest stones are a
cobble field ~40 m east. From the spring-low waterline it is a ~110 m swim, from the high-water line ~440 m. The bed is kept
plain sand 30 m round it (fading out to 45 m); the hatch thread cuts its 2x2 m terrain hole there (`Content/Europa/europa.json`),
and nothing of the seabed life grows, lies or settles within 4 m of it (`ULyudSeabedComponent::HabitatAt`).

## The surface from below (`M_LyudSea`, `tools/sea/sea_hlsl.py` UNDER_RAY_HLSL / UNDERSIDE_HLSL)

Looking up, the diver sees the same sea mesh, waves and normals as from above, from the water side. While the camera
is under, `ALyudSea` sets the material's `UnderLight` = (light 0..1, 1) and every sea pixel is shaded as the underside:
the eye's ray is refracted into the air (n = 1.33). Inside Snell's window (48.6° of straight up on still water) it
leaves into the sky: the sky light's capture along the refracted ray, ×n² as radiance goes, and the sun or Europa (the
view's directional light) where the refracted ray meets it, spread by the ripples' roughness, so the sun dances in
the window. Outside the window the light is wholly reflected: the deep water's own dim light mirrored. The waves tilt
every facet, so the window's edge ripples and breaks into patches, and toward the rim the reflection's share rises
steeply (Fresnel). Foam from below is a soft lit grey-white. The single-layer water's own shading assumes an eye in
the air (it would draw an opaque sheet of scattered light), so there the base layer is made opaque and black and the
underside is all emissive; the post process fogs it over the path from the eye like everything else (no caustics on
the surface: it skips shading model 10). With the camera over the water every output is as before. Tuning:
`UnderSlope` (0.5: the slopes as the eye under the surface sees them; the capillary glitter from above would
turn half the window into reflecting holes), `UnderLook` = (sky gain, sun gain, reflection gain, foam gain), `UnderWaterColor` (the fog's `WaterColor`).

Before (to 2026-11-01) the post process drew a flat window of its own (a fixed tint, a fake ripple) over any pixel
within 60 cm under the still level, and the real surface (an opaque sheet of scattered light) wherever a trough
dipped lower: the blotches seen looking up.

## The water round the eye (`PP_LyudUnderwater`, `tools/sea/sea_hlsl.py` UNDERWATER_LIB / UNDERWATER_HLSL)

Round 4 (2026-12-22): the water was one flat murk the same in every direction, the bed lit as if in air (a pale bed
glowing out of the dark green), a grid of sine blobs for caustics, and no shafts. Now, per pixel under the water:

- **Light that came down**: everything is dimmed by the water over it (half the light's own dimming, a quarter of its
  hue: the sand 10 m down is a dim greenish grey, a frond near the surface keeps its colour).
- **The water's own light along the ray**, with the light at each depth on it, integrated in closed form: brighter
  looking up toward the surface, darker looking down into the deep, as before looking level; the glow toward the sun.
- **Caustics**: two sums of three plane waves over a twice-warped plane, their zero sets crossing into a web of lines
  round darker cells (~0.5-1 m), projected along the refracted sun ray (they slide over stones as the sun moves), crisp
  with colour fringes in the shallows, broad and faint deeper, fading by 30 m from the eye, weaker in a rough sea, on
  whatever faces the sun; they redistribute the light (lines over, cells under), so the bed's mean is kept.
- **Shafts** (`lyud.Underwater.Shafts`, samples a pixel: 0 Low/Medium, 3 High, 4 Epic, phones 0): the same pattern,
  blurred, taken at a few jittered points along the ray as the light coming down through each (the jitter moves every
  frame; the temporal AA makes it a smooth beam): beams fan out round the sun's side and sway with the waves.
- **The weather, season and night** (`ALyudSea::UpdateUnderLook`, from the sea's own `SeaLook`, eased over minutes):
  under cloud dimmer and greyer, no caustics or shafts; a storm's silt murkier and paler; the summer's bloom a yellower
  green, a little murkier; winter clearest and bluest; night a cold blue-grey; a low sun warms caustics and shafts. The
  sea's underside (outside Snell's window) and the motes take the same water colour.
- **A diver's eye adapts**: the picture is lifted by a third of the eye depth's dimming.
- **Under the sea bed** (the flooded airlock and its shafts, `Open` 0): lamps light it; no downwelling, adaptation,
  caustics or shafts.

Cost: only while the camera is under; caustics only where they show (sunlit, facing the sun, not lost in the water,
within 30 m), shafts only in clear daylight and from High on. Console: `lyud.Underwater.Shafts <n>`,
`lyud.Underwater.Caustics <gain>` (0: none). Without the engine: `python3 tools/sea/hlsl_view.py under out.png` (the
old look | this one, compiled from the Custom node's code: a diver's views by day, toward the sun, down onto the bed,
under cloud, at dusk, in summer's murk).

## Plants (the plant system: `Private/Plants/PlantAlga.cpp`)

A new herb form, `EPlantHerbForm::Alga` with `FPlantAlga` (ribbons, sheet, forked fronds flat or round with a midrib, air
bladders and receptacles, filaments, kelp with holdfast, stalk and fingers; a year of growth and browning tips). Species
(`PlantHerbs::SeaSpecies`, names `plant.<id>.name` in ru/en/ja):

| Species | Where (ULyudSeabedComponent) |
|---|---|
| Eelgrass (Zostera marina) | meadows on sand 1.5-7.5 m; longest in August, tips brown and shed in autumn |
| Bladderwrack (Fucus vesiculosus) | stone tops to 3.5-6 m; bladders, ripe tips Sep-Dec |
| Furcellaria lumbricalis | stones deeper than the wrack; loose tumbled mats on the deep sand |
| Cladophora glomerata | green tufts on stones in the first 3.5 m, summer |
| Sea lettuce (Ulva) | shallow stones, summer |
| Oarweed (Laminaria digitata) | a few on the biggest reef blocks past 9 m (rare in the brackish Baltic) |

Each species is grown for the calendar's day in 3 seeds (the meshes regrow in place when their state changes) and drawn in
`M_LyudSeaAlga`: lean downstream with the current (drag against buoyancy), sway with the waves' orbits, flutter in the
eddies. Rocks: rounded erratics, split slabs and leaning pairs (`SeaLifeMeshes ReefRock`), cobble patches, blue mussels in
the crevices, shells on the sand; moon jellyfish from mid-June to mid-November.

## Round 11 (2026-12-23): the flat, the stones, the jellies

- **The tidal flat** (`ULyudSeabedComponent::Rebuild`, `Scatter`): life was laid only where the water stays at the lowest spring
  tide (4.5 m under the datum), so at high water a swimmer off the beach crossed some 300 m of bare sand. Now the bared
  flat's tiles (within 22 m of the eye) get cockle and gaper shells in patches, thicker along drift lines, lags of pebbles
  and cobbles where the sand thins, torn-off Furcellaria and wrack lying in the drift lines, and now and then an erratic with
  mussels at its foot: laid only under the water at the time and 60 cm under the datum (clear of the strandline's band and
  the beach's pickable finds). The open sand to 12 m gets the same scatter (it had one patch of shells a tile), drift weed
  only in the first 6 m and fewer shells deeper: the Europa hatch no longer stands on bare sand (nothing within 5.5 m of it).
  `M_LyudSeaAlga` holds weed still above the water (the ebb bares it). The eelgrass ring past 16 m is 15% thinner (the water
  has taken nine tenths of it there): it pays for the scatter, so the meadow's count (the bed's worst case) is lower.
- **The stones** (`M_SeaRock`, `sea_hlsl.ROCK_HLSL`; was a speckle of 12 cm cubes, the same grey on every stone): each stone
  (and each cobble of a patch) is one of the Baltic's erratics: grey granite, the pink rapakivi, black diabase, banded
  gneiss, a pale sandstone, with its crystals faded to their mean under a pixel; under the sea a brown-green film on the
  faces turned up, silt on the flattest tops, Hildenbrandia's red crust and bay barnacles on the shaded sides, darker
  undersides and crevices. The meshes (`SeaLifeMeshes`) have flat fracture faces (`FBuilder::Cut`): not smooth blobs. Shells
  are bigger and more (15 valves to 7.5 cm, sand gapers among the cockles): a scale to read the bed by. Parameters per kind
  (`Stone`, `Film`, `Silt`, `Crust`) are set by the component. `python3 tools/sea/hlsl_view.py rocks out.png` (before | now).
- **The motes** (`M_LyudSuspended`) were 2-11 mm quads: past 2-3 m under a pixel, so they flickered or were not drawn
  and the water read empty. They are kept at least ~1.4 pixels across, dimmed by the area they gained (the far ones a
  faint steady dust, the near ones as before), and the flecks toward the sun catch more of it (forward scattering).
- **Roaming fish** came in from 13 m (a sixth of a silver flank still shows there): now from 17-24 m, spread over the
  ring's area (`FishModel.h` `SpawnMin`).
- **Moon jellies** came back in 8-11 m from the eye (still a quarter visible there): now they come in at 10.5-13 m and
  `M_SeaJelly` fades them out between 6.6 and 10 m (`FadeNear`/`FadeFar`), so they drift out of the murk.

## Currents (`Private/Sea/SeaCurrent.cpp`, plain C++)

`ULyudUnderwaterSubsystem::CurrentAt / MeanCurrentAt` (cm/s): the tidal stream along the coast (north with the flood, up to
~0.33 m/s at springs at mid-tide), filling and draining across the flat; the wind's longshore current (~2% of the alongshore
sea-state wind, a jet over the bars); a drag layer under the surface; divergence-free eddies a few metres across (more over
stones); a log layer slowing it toward the bed. Materials get `MPC_LyudUnderwater` (`Current`: the mean at the eye's depth
and the turbulence, `CurrentDrift`: how far the water has carried things, `Eye`: under water, depth, level, light).
The motes (`M_LyudSuspended`: 1800 quads in a 14 m cube round the eye, placed and carried only in the vertex shader, after
the underwater fog) show the water moving.

## Fish (`Private/Sea/FishModel.cpp` plain C++; drawn by `ALyudSeaLife`)

Since 2026-11-07 the fish live in a food web ([ecosystem.md](ecosystem.md)): 18 more animals (smelt, twaite shad, whitefish,
salmon, roach, vimba, eel, rock gunnel, straightnose pipefish, fourhorn sculpin, black goby, ninespine stickleback, brown
shrimp, Saduria, Harris mud crab, amphipods, mysids, grey seals), two new ways (crawlers on the bed, mysid swarms), their
numbers from `ULyudEcosystem`, and hunters and ambushers that really catch what the web says they eat. The table below is
the first sixteen.

| Species | Way |
|---|---|
| Baltic herring, sprat | schools in mid water (autumn inshore); open round a diver; bolt from hunters |
| Sand eel | schools over sand, dive into it when struck (out again in 20-60 s), nothing at night |
| Three-spined stickleback, perch | loose shoals by weed and stones |
| Cod (more at night), sea trout | lone hunters: cruise, pick a school within 12 m, strike, rest |
| Garfish | small groups under the surface, May-September only |
| Round goby (stones), sand goby (sand) | sit facing the current, hop, dart off |
| Eelpout, shorthorn sculpin, lumpsucker (Feb-Jun) | lurk among the stones |
| Flounder (sand), turbot (sand and gravel) | lie flat, glide off a few metres when you come close |
| Broadnosed pipefish | stands head up in the eelgrass, May-October |

Bottom fish are settled per 6 m cell from a hash (the same fish in the same place every visit; one whose spot the ebb
leaves dry hides in the sand until the flood is back over it); roamers come in from beyond
13 m (out of sight) and leave beyond 31 m. Meshes: Blender (`blender/fish/build_fish.py`, a parametric generator, one
species file each in `blender/fish/species/`), imported by `unreal/scripts/import_fish.sh` to `/Game/Sea/Fish/SM_<Id>`,
`T_<Id>_D`; a species without a mesh swims as the old code-built fish. `M_LyudFish` / `M_LyudFishFin` bend them with
per-instance data (phase, beat, bend into a turn) and the vertex colours (along the body, flexibility, paired fins).

### 2026-12-22: the swimming, fins and limbs polished

Every fish and sea animal was built, linted (all 40 ok, triangle counts and textures unchanged) and played offline with
`blender/fish/swim_preview.py` (the shader's wave in numpy: `renders/sea-1222/`). What changed:

- **The harbour porpoise beats its flukes up and down.** M_LyudFish has a `Dorsal` switch: the wave goes into the vertical
  plane (a whale's), the turn still yaws. It used to wag sideways like a fish. The grey seal stays side to side: a true seal
  swims by sweeping its hind flippers left and right.
- **Diving birds hold still and kick.** Cormorant and eider bodies no longer undulate (amplitude 0.012 from 0.09); both feet
  kick together at the beat (`PadRate` 1, `Paddle` 2.6).
- **Fins and limbs hinge at their roots.** B (COLOR_0 blue) is now the stroke's weight, 0 at the base .. 1 at the tip (fish
  paired fins by row; sea-life limbs by distance from the body). Before, B = 1 lifted a whole pectoral fin or leg off the body.
- **Crustacean legs walk.** `Gait` 1 (crawlers and mysids): left against right, a wave running forward along the legs, a fore-aft
  swing plus a lift; fish fins still scull together.
- **Head recoil.** The body wave's envelope is 0.08 - 0.4u + 1.32u² (a little head yaw against the tail, least at a sixth of the
  body, 1 at the tail) in place of 0.03 + 0.97u² (a rigid head).
- **A seamless loop.** The fin-margin ripple ran at 1.3 x the phase, which the game wraps every 16 beats: a jump every 16 beats.
  All rates are now multiples of 1/16 (1.25, 0.5, 1).
- **Fins without holes or combs.** The fins are alpha-masked at 0.3 in the game, so a membrane painted at 0.3-0.45 with noise
  had holes, and rays drawn past the membrane read as a comb. Membranes now paint at 0.6-0.85 up to a short ragged margin, soft
  rays end at it (spines still stick out on spiny fins), and a veiled fin (low `alpha`) is painted paler and greener instead.
  The Blender previews mask at 0.3 too, so they show what the game shows.

Per-species numbers: `UnderwaterLookOf` (LyudUnderwater.cpp): Silver, Amp, Dorsal, Paddle, PadRate, Gait; the same in
`swim_preview.py`'s `look()`.

## Cost

Nothing runs or is drawn unless the eye is under the water or within 5 m over it (8 m for the bed's life); away from the sea
the instances and the fish are freed. The weed and stones are laid again only when the eye crosses an 8 m tile, and then
only the tiles that came into the ring round the eye's tile, or changed in it (the near band's eelgrass density round the
eye; the tidal flat's when the tide has moved a 10 cm step; a tile whose ground wasn't there yet), are laid: their pieces
take the instances freed by the tiles that left (moved in place), the rest go on the end or come off it; no kind is
cleared or sent again, no render state remade (`ULyudSeabedComponent::CommitBed`). A new day (the season's thinning), a
plant's mesh come or gone, the density or the radius lay the whole ring again once. `lyud.Seabed.Incremental 0` lays and
sends everything at every crossing as before. Each tile is laid from its tile, its band round the eye's tile and that
context alone (the ring is centred on the eye's tile, no longer on the point where the eye crossed into it), so kept and
re-laid tiles are the same: `tools/seabedsim/run.sh` builds the layout and commit code out of `LyudSeabed.cpp` against a
mock and swims 600 crossings with the tide, the season, a mesh and the mask changing, removing in order and by swapping:
0 mismatches against the full layout after every commit, instances touched per crossing ~2000 -> ~550, 0 clears and 0
render states remade (the mock bed is sparser than the game's: the game's ratio is larger, its eelgrass lies near the
eye). The last commit's numbers end `ULyudSeabedComponent::GetDebugReport`. The fish move
their instances in place every frame (no render state rebuild), out of Lumen and the distance fields, without shadows.
Console: `lyud.SeaLife 0`, `lyud.SeaLife.Fish 0`, `lyud.SeaLife.Motes 0`, `lyud.SeaLife.Density`, `lyud.SeaLife.Debug 1`,
`lyud.Current.Speed <m/s>` (forced along the coast), `lyud.Seabed 0`, `lyud.Seabed.Radius <m>`, `lyud.Seabed.Incremental 0`, `lyud.Underwater.Shafts`,
`lyud.Underwater.Caustics`.

Measured 2026-11-01 (offscreen, the shared Mac under load, so absolute times are high): the bench route with
`lyud.SeaLife 0; lyud.Seabed 0` against everything on, one process, two rounds: 0% everywhere (hall to flight: the life is
idle out of the water). In an eelgrass meadow by a reef, 9 m down, ~400 fish round the eye: 55-65 ms with everything,
57 ms with no underwater life at all (`UWTEST_PERF=1`), within the run's noise.

## Checks

- `tools/underwater/run.sh test`: the tidal stream and the wind's current in range, slower at the bed, divergence-free
  eddies; the fish over four depths: never under the bed or out of the water, never faster than they swim, 14 of 16
  species about in October and no garfish, herring keep their school, a flounder glides off when approached.
- `unreal/scripts/test_underwater.sh` (offscreen, `UWTEST_ONLY=a,b`): a line of depths off the beach, the hatch's spot, a
  meadow, a reef, wrack, cobbles, each fish, the current still and at 0.6 m/s, from the surface, a reef at night, the
  surface from below by day and night (`up_*`: into the window, its edge, straight up, from just under) and the same
  sea from 2.5 m over it (`above_sea`, `above_night`) → `Saved/UnderwaterTest/<step>.png`.
- `blender/fish/`: `tools/fish_build.sh` builds, lints and previews the fish (`export/contact.png`).
