# Topi and the river Ural

**Topi** is the dune land east of the town: Baltic sand dunes with marram grass that go on for ever, a place the mind
cannot bear. Warning signs stand where it begins. By day the hero cannot get far: the place presses on him and he
turns back by himself. At night one path leads through the dunes to the **Ural**, a river of light that is only there
in the dark. He can walk into it; he dissolves in it and wakes at the computer in the club. The river is white: milky, glowing
light with a faint cold blue at its edges, sparks and little lights rising from it.

Topi lies along the whole east (inland) edge of the map: walk east out of the town along its main axis (Y 905),
~850 m from the centre. The sand starts at about map X -1175 (it shows over the ground from ~X -1240), has climbed
the inland ridge from behind and stands ~10 m over its crest. The map's landscape ends at X -1300; everything east
of it is Topi's own ground. From the crest the dunes fall to a plain ~30 m under the club's floor and go on east.

The model works in its own frame ("local": LX along the sand's edge toward the south, LY across it, the edge at
LY -775, Topi toward -LY): `FModel::ToLocal` / `FromLocal`, map X = LY - 400, map Y = 1188 - LX.

## Where

| | map (X, Y) m |
|---|---|
| The sand's edge, the signs | (-1178, 904), (-1200, 888) by the path; five more along the edge (Y 288..1638) |
| Map marker `topi` (known from the start) | (-1225, 905) |
| The path (`FModel::Path`, 1.1 km) | from (-1170, 905) east over the crest and through the dunes |
| The river Ural | along X ≈ -2240 (`FModel::RiverPoint`), runs south, endless both ways (14 km of it are drawn) |
| The path's end: the sign «Урал», the towels | (-2165, 1038) |

## The parts

- `Private/Topi/TopiModel.{h,cpp}`: the land in plain C++ (no Unreal types). `Height` / `Sample`: the great dune over
  the map's edge, dunes of five sizes under one wind (240 m, 78 m and 19 m near; 1.1 km and 5 km "mega" dunes deep
  inside, which is what the horizon is made of; a 165 m family askew to the big one; 9 m knee-high sand waves),
  marram hummocks (teardrop mounds of caught sand, up to 1.35 m, where the grass is thick, with the grass on them and bare
  lanes between, in colonies: never on slip faces or the path), blowouts (bare wind-scooped bowls 16 to 34 m across
  with a rim of thrown sand down the wind, among the marram), star dunes past the river (lone three-armed mountains of
  sand 70 to 220 m high, one to some 1.3 km cells: the skyline is cut from them and from the mega ranges, which begin
  right behind the river), the river's plain (old bars, pans, a berm at the water) and channel, marram density. `Path`,
  `RiverPoint`, `RiverDirection`, `RiverFlow`, `RiverDepth`, `Near`. `Pressure(x, y, night)` and `WayOut`: what the place does to
  the hero. Thread-safe, any x and y.
- `tools/topi.py` writes `Content/Topi/topi_edge.tbl`: the map's own ground (`world_map.height`) in the strip where
  the sand lies over the landscape. **Rerun it when `tools/world_map.py` changes the land east of X -1100 or the map's Y extent**
  (`python3 tools/topi.py --check` fails when the committed table is stale).
- **The dune's foot** (round 8, 2026-12-22): the sand came up out of the landscape's grass along a hard line at every Y
  (X ~-1237..-1265), pale grey quartz against green. Now the landscape has the blown sand on its side: `tools/topi/run.sh
  foot > tools/topi/topi_foot.txt` records where the sand comes up along each row (**rerun it after any change to the
  great dune or to topi_edge.tbl**, then rebuild the terrain), `tools/topi.py` `drift(x, y)` gives 1 under the foot thinning
  toward the town over a band that wavers between ~10 and ~45 m (tongues along the wind), `tools/terrain.py` hands it to
  the generator as one more input byte (`drift`), and `TerrainGen.cpp` lays the existing **Sand** layer by it: thicker in
  hollows and in the lee of rises, patchy at the grass roots where it thins (the material's height blend lets grass tips
  through), none on protected ground (paths, the North river's plain: there tools/north_river.py `foot_sand` lays it, docs/north.md "The river's head"), the track's worn middle or steep ground, a third
  less under trees, no beach grass on it. No new layer, texture or instance; the landscape's grass under the sand thins
  with it (fewer grass instances, most of them were hidden under Topi anyway). And `M_TopiSand` takes the landscape's
  sand colour at its foot (`Topi.FootBlend`: linear x (0.944, 0.836, 0.736), roughness 0.82: M_Ground's Sand photo mean x
  LOOK is 0.54 0.46 0.36 against Topi's ~0.57 0.55 0.49), turning to its own paler, greyer quartz over the next ~100 m.
- `tools/topi/run.sh test | map | profile | section`: checks (the sand covers the map's edge, no steps, slopes, the
  path is walkable and ends in water deep enough, the pressure rules) and pictures (`Saved/Topi/topi_near.png`, 1 m per
  pixel with the path in red; `topi_far.png`). `run.sh grid x0 y0 size step` prints the ground and the marram over a square. `run.sh view out.ppm x y tx ty [sun azimuth] [sun elevation] [eye height]`
  draws the model from a standing eye looking at (tx, ty), ray-marched with a sun and cast shadows (~40 s): the way to
  judge silhouettes and near relief without the engine.
- `ALyudTopi` (`Public/Topi/LyudTopi.h`): spawned at play by `ULyudTopiSubsystem` in any world with `ALyudSky`
  (nothing is placed in the level). The ground is a quadtree of chunks round the camera: 128 m chunks of 2 m cells
  underfoot, each level twice as coarse, out to 40 km. Chunks are built on worker threads (`lyud.Topi.Workers`),
  turned into `UProceduralMeshComponent`s within a per-frame budget (`lyud.Topi.BudgetMs`), built once and kept;
  the least recently wanted are freed past `SpareChunks`. Only the finest chunks collide (async cooking); `HoldHero`
  keeps the player on the sand while the chunk under him cooks. Marram grass: `AProceduralGrass` patches on the finest
  chunks. It also builds the river's ribbon, the curtain of glow over it (520 m high: seen from far off), the motes
  of light over the water and along the path, and three lights by the path's end.
- `ULyudTopiMind` (component "Mind"): the pressure, the post process, turning back, the stream, the dive and the wake,
  the music. `AHeroCharacter::SetSpeedScale` and `ULyudSoundscapeSubsystem::SetMusicHold` were added for it.
- `ULyudTopiProps` (component "Props"): the signs, the stakes along the path, the Ural sign, the towels.
- Materials: `unreal/scripts/make_topi_materials.py` (HLSL in `tools/topi/topi_hlsl.py`) makes `/Game/Topi/M_TopiSand`
  (wind ripples, mineral streaks, sand streaming in the wind from `MPC_LyudWeather.Wind`, and the far dunes' slow
  heave: a world position offset past ~450 m that grows with distance and with the hero's unrest; at night the wet
  bed and its margin give a faint cold-white light of their own), `M_TopiRiver`, `M_TopiGlow`, `M_TopiMotes`.
  `python3 tools/topi/hlsl_view.py check` compiles every Custom node's HLSL as C++ (clang vectors stand in for HLSL's:
  typos and type clashes fail here before the Mac); `hlsl_view.py river out.png [bank|air|along] [t s] [exposure]`
  draws the river's material from the bank or the air over dark sand (colour and structure, not the game's exposure).
- **The river's look** (2026-12-22, the owner: "white, a bluish white, glowing, as if made of whiteness, with sparks and
  little lights, a few of them pale blue"): the water is milky white light, whitest down the middle, going a faint
  cold blue toward the banks and in the troughs between its slow luminous currents (broad soft veins drifting at a
  third of the stream's speed, bent by a slower noise, and a slow breath running down the river); it is nearly opaque
  mid-stream. Three sizes of sparks ride the stream in cells, almost all white, about one in six pale blue, each
  drifting toward ice and back. The motes rise up to ~3 m off the water, white with a few pale blue, the big soft
  ones a cold white; the curtain is white at its foot and pale blue as it rises; the three lights by the path's end,
  the dive's whiteout and its post process tint are the same cold white (was teal / sea-green / cyan).
  Tuning without rebuilding: `lyud.Topi.RiverBright` scales the water, the curtain and the motes together.
  `lyud.Topi.Motes` (scalability, Effects: 0.5 / 0.75 / 1 / 1 / 1, phones 0.35..0.75) is the share of the 7 900 motes
  drawn: the rest fold to a point in the material's vertex shader (no pixels: the additive overdraw is their cost).
- **The land's look, round 4** (2026-12-22):
  - *Marram in tussocks.* Topi grows its own grass preset `TopiMarram` (`GrassSpecies.cpp`), not the beach's `MarramGrass`:
    34 stiff leaves of four vertex rows from a 0.2 m base (12 of five before), fountaining out, about a third of them last
    years' dead straw (`FGrassSpecies::DeadShare`: those blades lie further out and shorter and carry vertex colour B = 1,
    which `M_PlantGrass` takes to the dry colour in every season), the green the glaucous grey-green of the real plant.
    `ALyudTopi::GrowGrass` asks for under half the tufts (DensityScale 2.6 -> 1.2), so a patch draws ~7 % fewer
    triangles (170 a tuft against 84) in half the instances: clumps on the hummocks instead of a scatter of thin tufts.
    `FGrassSpecies::BladeRows` (0 = by height, as before) and `DeadShare` (0) leave every other grass as it was.
    `python3 tools/topi/marram_view.py out.png both[_close]` renders a patch of the real dunes with both (Cycles, `pip install bpy`).
  - *Ripples.* They lie in fields with smoother wind-packed sand between (a 23 m noise), and at night they are let down to
    40 %: the river's light comes in low across the sand and turned full-height ripples into black and white bars.
  - *The props by the water at night.* The board «Урал», the towels and the stakes within ~150 m of the water take a faint
    light of their own (`ULyudTopiProps::SetNightFill`, material parameter `NightFill` of `M_TP_Baked`, `M_TP_BakedCloth`,
    `M_TP_SignWorn`): the river's light given back by the pale sand round them, full on the bank, half 40 m off. They stood
    as black cut-outs against the river. No light is added: it is the props' own emissive, 0 by day.
  - `python3 tools/topi/hlsl_view.py sand out.png [day|night] [bank|path|sign|dunes|low] [exposure] [fill]` draws the
    real ground (TopiModel) with the sand's own HLSL, the river, the three bank lights and the Ural board (a stand-in)
    with its night fill; `TOPI_HLSL=<another topi_hlsl.py>` draws with another copy (main's, for before/after).
    Previews: `/mnt/project-files/round4-1222/topi/`.
- **The river's banks, round 8** (2026-12-22): the water met the sand along two ruled parallel lines (one width
  everywhere, the same bank on both sides, the ribbon's own edge fading at a fixed distance from the middle).
  - *Channel* (`TopiModel.cpp` `Channel`, `FModel::RiverEdges`): a third, ~270 m meander on the middle line (the river
    bends out of sight both ways from the bank); the width swells and narrows (13..30 m from the middle line to either edge) and the edge
    wanders by a metre or two (21 m and 6.5 m noise, the finer one only on ground drawn at <= 3 m cells). In each bend
    the deepest water swings toward the outside under a **cut bank** (a scarp here, a slumped slope there: 0.2..0.9
    rise; up to ~1.3 m over the plain, its top rising and falling), and on the inside a **point bar** shoals over
    metres and rises gently (0.06..0.18); scroll bars are stronger there. The path comes out on a point bar: wade-in shallows by the towels.
  - *Wet sand and strand* (vertex colour g, b of the sand): the wet margin is by height over the water (wide on a point
    bar, a line under a cut bank), not a band at a fixed distance; along the highest the water came lies a strand line
    of dead straw in clumps (`SAND_COLOR` "wrack").
  - *Water* (`ALyudTopi::BuildRiver`, `RIVER`): the ribbon follows each side's edge (9 vertices across, 0 over the
    thalweg, +-1 at the edges) and runs on 6 m under the sand, so the visible edge is where the sand comes out of the
    water. `M_TopiRiver` reads the water's depth from the scene depth (`WATER_DEPTH`): over the shallows the milk thins
    to a pale blue film over the wet sand, with a faint lapping line where it ends. The streaming sparks and the
    risers keep to the water; the Ural board and the towels stand back from the near edge where it is.
  - Checks: `run.sh test` has the width's range, a cut bank, a point bar and the shoaling where the path comes out.
    Previews: `/mnt/project-files/round8-1222/topi/`.
- Props: `blender/topi/props.py`, `tools/make_topi_signs.py`, `unreal/scripts/import_topi.sh`.
- Sound: `audio/sounds.json` ids `topi_1`, `ural_1` (music), `topi_heart`, `ural_hum` (loops).

## The rules

- **Day**: the pressure grows with every step into Topi (0 at 70 m, full ~330 m in).
- **Night** (`ALyudTopi::Night()`, from the sun's altitude: the river comes up between -1.5 and -7 degrees): no
  pressure within ~26 m of the path, full 70 m off it; calm by the river within ~230 m of the path's end; no way past
  the river. Motes of light blown from the river mark the path, and stakes with rags stand along it.
- He talks to himself as the place opens (`ULyudTopiMind::UpdateThoughts`, no input, each at most once in 20 minutes):
  by day among the first dunes `line.hero.topi.see.1`; at night on the path `glow.1`, in sight of the river `river.1`, by the
  towels `towels.1`. Subtitles work now; the voices wait for generation together with `turn.1..4` and `wake.1`.
- At full pressure the hero turns round and walks out for a few seconds (`line.hero.topi.turn.1..4`), event
  `topi_turned_back`.
- In the river (night only; the channel is dry sand by day) the stream pushes him south; in to the chest he dives:
  ~9 s of light, then he wakes at `PlayerStart_WakeUp` at 07:30 the next morning (`line.hero.topi.wake.1`), event
  `ural_dissolved`, `TimesDissolved` saved.

## Quest

`topi_plates` (docs/quests.md "The edge quests"): the librarian asks for a photograph of the plates for the local
history folder, and not to go past them. It names neither the river nor the light's source.

## Console and dev mode

`lyud.Topi 0` (hide, for A/B benchmarks), `lyud.Topi.Night 1` (the river now; -1 = by the sun), `lyud.Topi.Calm 1`
(no pressure), `lyud.Topi.TurnBack`, `lyud.Topi.Dissolve`, `lyud.Topi.Debug 1`, `lyud.Topi.Heave`, `lyud.Topi.Grass`,
`lyud.Topi.Props`, `lyud.Topi.RiverBright`, `lyud.Topi.Motes`. Teleports: `Content/Dev/teleports/topi.json` (`topi_edge`, `topi_dunes`, `topi_path`, `ural_bank`).

## Known gaps

- The board «Урал» is painted on its front only: from the water one sees its plain plank back (lit at night by the fill).
  Painting the back too needs a back slot of its own in `props.py` (the picture slot's baked AO is laid out 0..1 and
  may not be shared by mirrored faces) and its import.
- The forest of the inland ridge (X -1300..-880) stands in the first ~60 m of the sand: its trees rise out of the
  dune's face, half buried.
- Past the map's north and south ends the sand's edge goes on with the ground of the map's last row.
- The M map ends at X -1300: the river is not on it (it is a secret).
- Chunks of different sizes meet with skirts, not stitched edges.
