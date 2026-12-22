# Flowering of trees and shrubs

Every tree and shrub species of the procedural plant system (`FPlantSpecies::Blossom`, `FPlantBlossom`) has a
flowering season: catkins on birch, alder, poplar, aspen and oak, blossom on apple, rowan, maple and sea buckthorn,
flowering cones on pine, spruce and juniper. Herbs and house plants keep their own flowers (`FPlantHerb`).

## Calendar

`PlantModel::Season(species, seed, day)` reads the day of the year from `UGameCalendar` (through the plant's
`CurrentDay()`), shifts it by the tree's own phenology jitter (so neighbours bloom a few days apart) and gives
`Bloom` (how much is out), `BloomOpen` (their size), `BloomAge` (0 fresh .. 1 spent), `BloomTint` and `BloomLook`.
A flower opens from `StartDay`, is full at `PeakDay` and has gone by `EndDay`; `Bloom` falls with the square of the
age so most of them drop in the last third. Nothing is stored: it is a pure function of the date, like leaves and fruit.

Approximate peak days (Kaliningrad coast): alder 76 (mid-March), aspen 90, poplars 100 (10 April), birches 118-128
(end of April), maple 120, oak 133, apple 134 (mid-May), spruce 138, pines 150, rowan 150 (end of May).

## Drawing

* **Near** (`AProceduralPlant`, inside `SummaryDistance`): `FPlantSkeleton::Evaluate` puts `Out.Blossoms` instances on
  the twig tips (spurs on apple), at most `250000 / triangles per instance` (3000) per tree, thinning as the bloom
  goes over. One ISM (`BloomComponent`) draws them with the leaf material (`M_PlantLeaf`: sway, flutter, per-instance
  shade) and the species' atlas (`PlantMeshes::BuildBlossomAtlas`), no shadows, culled at ~1000 flower sizes.
  The thin twigs also take on the flower colour (`TwigColour`), a haze that the drawn flowers alone do not give.
* **Far** (`UTreeBakeCache`, forests and plants beyond `SummaryDistance`): the bake has a fourth mesh section
  "Bloom" on LOD0 and LOD1 only (LOD1: every third, 1.6x larger), never shadow casting; LOD2+ carry no flowers, only
  the colour: leaf and card colour and twig colour are mixed toward `BloomLook` by `FarTint * Bloom`.
  A bake is remade when the day has moved 5 days; a far plant now takes the newer bake over as soon as it is ready
  (before, at its next re-shape, which at a game-clock speed of 1 is hours later).

## Adding or tuning

Presets live in `ApplyBlossom` (PlantSpecies.cpp), keyed by species name; a new species gets a `Form`
(`Catkin`, `Blossom`, `Cone`), its days, size, colours and `FarTint`. `lyud.PlantBloom 0` switches all of it off
(plants and bakes follow when they next re-shape or re-bake). Check: `unreal/scripts/make_plant_bloom_level.py`,
then `shoot_plant_bloom.py` (offscreen; `BLOOM_ONLY`, `BLOOM_QUICK`).

## The North

The North's shrubs (`PlantSpeciesNorth.cpp`) set their `Blossom` in the species itself, not through `ApplyBlossom`;
the dates are Kamchatka's, a month or more after the coast's:

| Species | Form | Days (start..end, peak) | Look |
|---|---|---|---|
| SiberianDwarfPine | Cone | 172..200, 186 | purple-red male cones in clusters at the shoot bases |
| DwarfAlder | Catkin | 150..180, 165 | yellow-green hanging catkins as the leaves open, two to a twig |
| GoldenRhododendron | Blossom | 158..192, 175 | pale yellow five-petalled flowers, six to a cluster, as the snow goes |
| SakhalinWillow | Catkin | 145..170, 156 | small yellow hanging catkins as the leaves come, two to a twig |
| BarWillow | Cone | 128..158, 140 | upright silver-yellow pussy catkins on the bare wands, before the leaves |

The North's herbs flower through `FPlantHerb` like the rest: fireweed 192..242 (magenta), mountain avens 168..205
(white), cotton grass 175..228 (white heads); the river valley's Kamchatka meadowsweet 192..228 (cream plumes),
cow parsnip 180..218 (white umbels); river sedge draws none. Check: the bloom level lists the North's shrubs (`make_plant_bloom_level.py`,
`shoot_plant_bloom.py`); `make_plant_north_level.py` / `shoot_plant_north.py` show all eleven by age and season.

## Garden crops

The allotment's six crops (`PlantSpeciesGarden.cpp`, `PlantHerbs::GardenSpecies()`, docs/allotment.md) are herbs of the
procedural plant system like the rest, one `AProceduralPlant` to a bed cell (0.6 x 1.2 m):

| Species | Form | Look when grown |
|---|---|---|
| GardenRadish | Rosette, annual, `Berry` | low rosette (~0.12 m) of rough lyre-shaped leaves; one red ball on a 4 cm stalk: the root's shoulder showing at the soil |
| GardenDill | Bush, annual, `Disc` | 2 thin blue-green stems 0.65-0.9 m, thread-fine leaves (7 leaflet pairs), flat yellow-green umbels |
| GardenStrawberry | Rosette, perennial, `Berry` | ~0.15 m rosette of three-lobed leaves on long stalks; red berries, 4 in 10 still white flowers |
| GardenPotato | Bush, annual, `Five` | bushy 0.5-0.6 m clump, dark compound leaves, white and lilac flowers |
| GardenTomato | Bush, annual, `Berry` | 0.8-1.15 m leggy stems, compound leaves, round red fruit ~5 cm, 3 in 10 still yellow flowers |
| GardenSunflower | Bush, annual, `Daisy` | one thick stem 1.4-2 m, big heart-shaped leaves, a nodding 0.28 m head (yellow rays, broad brown disc) |

`EPlantFlowerForm::Berry` (appended to the enum) is a smooth low-poly ball (34 vertices, 64 triangles) `FlowerSize`
across, hanging under each flower's place, coloured by `FlowerColours`; `Petals` (0..10) is how many of every ten places
carry a small five-pointed flower in `CentreColour` instead. A `Daisy` over 15 cm (the sunflower) gets a seed disc of 60%
of the head and nods to the side. A grown crop is 1-11k triangles (potato the most, then tomato and dill).

**SetGrowth.** The garden pins each plant: `AProceduralPlant::SetGrowth(float Growth01, float DayOfYear)`, Growth01 0
just sprouted .. 1 full grown and ripe. A pinned herb takes `PlantHerbs::GrownState`: alive and in leaf whatever the
calendar, the size of its growth (a sprout is the young plant scaled down to 35%), flowers and fruit from 0.4, all out by
0.9; no demo growth, no aging. It is re-shaped only by the call, the mesh only when the visible state moved (~2.5% of
growth), and its Tick does nothing (it ticks every 5 s). `ClearGrowth()` hands it back to the calendar;
`SetWithered(bool)` browns it through, drops a third of its leaves and all flowers and fruit (one rebuild); `bAllowPick
= false` keeps E and the pick prompt for the garden. A garden crop: `Pot = None`, `bSnapToGround`, `bAllowPick = false`,
ideally `SetGrowth` before `FinishSpawning`. Placed on their own the crops live by the calendar: the annuals from their
sowing day (115-140) to the frost (275-290), flowering in their weeks.

## Seasons of the far trees, the grass and the rain (2026-12-22)

**A wood turns tree by tree.** A forest draws all its trees of a kind (species, one of three seeds, one of two ages) with
one baked mesh and one material instance (`UTreeBakeCache`), so a birch wood used to turn gold as one tree, in the step
of a rebake every 14 days. Now `UTreeBakeCache::ApplyColours` (`PlantModel::FarColours`, pure) sets each kind's colours
every quarter of a game day without touching the mesh (at most 8 kinds a frame): the crown's colour today (the leaves
still on, by bucket), and the crowns of a tree `FarSpreadDays` (max(7, 1.5 x PhenologyJitter)) behind and ahead.
`M_PlantLeaf` / `M_PlantNeedle` (`unreal/scripts/leaf_tint.py`) give every far tree its own place between them by a
hash of where it stands (`PerTree`; the instance's position, so a lone plant's far mesh and a forest's agree; 0.5 m grid),
and its own hue (`Variety`: a little in summer, lemon to orange as they turn). In the fall the cards (LOD2 on, masked)
lose as much coverage as the kind's leaves have fallen since the bake (`Thin`; trees ahead in the season first), so a far
wood thins day by day. A lone plant's far tree (`Request(..., bSpread = false)`) keeps its own colour (it swaps with its
live self at `SummaryDistance`). Defaults of the new parameters give exactly the old look (live plants, vines, blossom).
Check: `tools/plantsim/run.sh tint out.ppm` (the HLSL compiled as C++; left main, right now; fails if a tree's colour
jumps in a quarter day).

**Grass in patches.** `AProceduralGrass` gives each tuft its ground's dry-proneness (`PlantModel::GrassDryPatch`, ~9 m
and ~3 m value noise, the same for every patch, 70% of the per-tuft data with 30% its own). `M_PlantGrass` spreads the
spring green-up and the autumn yellowing into patches (most while turning), lays hay-coloured spots on the dry-prone
ground in late July..early September (`Summer`, set by `ApplySeason`) and in a dry spell (`FloorWeather.z`), darkens and
glosses it in rain (`.x`; grass draws no decals, so the rain's wet decal never reached it) and greys the upper blades
in hoar frost (`.y`). Check: `tools/plantsim/run.sh grass out.ppm` (MeadowGrass from above through the year and weather).

**Wet trees.** The bark (darker x0.6, roughness 0.92 -> 0.5) and leaves and needles (x0.8, 0.55 -> 0.3) darken and gloss
by `MPC_LyudWeather.FloorWeather.x` (the wetness `AForestFloor` eases toward the rain's); `Outdoor` 0 keeps house plants dry.

**Low herb mats under the snow** (lingonberry, mountain avens in a grass patch) flatten into it from 15% to 45% of the
snow on the ground (`M_FloorPlant`'s `Sink`) and only then hide, instead of switching off at 30%.

Mac: `make_plant_materials.py`, `make_needle_material.py`, `make_grass_material.py`, `make_forestfloor_materials.py`
(all headless; `make_winter_materials.py` reruns the first two itself), then the C++ build. Cost: a few ALU per
leaf/grass pixel; no new per-frame CPU work (the colours are set at most every quarter game day per kind).
