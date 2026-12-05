# Bird life

The wild birds of the outdoor map: about 2270 birds of 36 species (1200 of them starlings) that live where their species would,
keep their day by the game calendar, deal with each other and with hawks, and perceive the player. The
species' looks, sizes and animations are the species table's (`Content/BirdsData/species.json`,
`Public/Birds/BirdSpecies.h`); this is their behaviour.

## Files

| What | Where |
|---|---|
| Simulation, plain C++ (no Unreal types) | `Source/Lyudmilovsk/Private/Birds/BirdSim.h/.cpp` |
| Each species' ecology and temper, its daily routine | `Private/Birds/BirdEcology.cpp` |
| The starlings' evening murmuration | `Private/Birds/BirdMurmur.h/.cpp` |
| The Academgorodok's power lines (poles, wires; the birds' wire perches) | `tools/academ_wires.py` -> `Content/BirdsData/wires.json`, `Private/World/LyudWires.cpp` |
| Game side: subsystem, drawing, API | `Public/Birds/BirdLife.h`, `Private/Birds/BirdLife.cpp` |
| Places birds can be, from the map | `tools/bird_habitats.py` -> `Content/BirdsData/bird_habitats.json`, `bird_world.bin` |
| The North's places (north of Y 1450), from its land functions | `tools/bird_habitats_north.py` (used by bird_habitats.py; `python3 tools/bird_habitats_north.py` prints its extras) |
| The brook's places (the Aton coast, `tools/south.py`): its edges and stones, its mouth, the fishermen's shed | `tools/bird_habitats_brook.py` (used by bird_habitats.py; `python3 tools/bird_habitats_brook.py` prints them) |
| Run it outside the engine, tests, maps | `tools/birdsim/run.sh day|test|trace`, `tools/birdsim/render_birds.py` |
| Offscreen play test | `unreal/scripts/test_birds.sh` (test_birds.py) |

Rebuild the habitats whenever `tools/world_map.py`, `tools/north.py`, `tools/north_river.py`, `tools/south.py`, the terrain or the wires change: `python3 tools/academ_wires.py && python3 tools/bird_habitats.py`.
Without the built terrain (a cloud checkout: `tools/terrain.py` falls back to the macro height, and a full run would move
thousands of sites), `python3 tools/bird_habitats.py --only-brook` appends just the brook's sites to the committed
`bird_habitats.json` (every other site kept byte for byte, `bird_world.bin` untouched); the next full run on the Mac
gives them their exact heights.

## How it works

**Places.** `bird_habitats.py` writes ~7350 sites of 15 kinds: sea, beach (wet sand), the clay cliff's face,
meadows and fields, reed, streets and yards, roof ridges and eaves (the Academgorodok's houses), the church tower, wires
(the cable car's ropes and the Academgorodok's power lines, each conductor in sagging pieces of up to 4 m), gardens,
broadleaf and conifer crowns, the forest floor, and the brook's two (below): its edges (Brook) and its mouth (Mouth).
The kinds are stored by index (`KINDS` in bird_habitats.py, `LyudBirds::EHabitat`, same order): a new kind goes at the end. A site is a point or a segment (a ridge, a rope) with a patch
round it. In the game the guessed tree sites are replaced by the real crowns of the forests and hero plants
(`AProceduralForest::ForEachTree`, `PlantModel::Summary`), so birds sit in real trees. An 8 m grid of the ground
and of the tallest thing on it (crowns, roofs) keeps flights over obstacles.

**The North** (north of Y 1450, docs/north.md; `bird_habitats_north.py`, its own random stream so the town's sites
do not move when the North changes). No new kinds: the North is made of the same 13, picked from the land functions.
Trees from `world_map.forest_cover` and the North's mixes: old forest on the ridge is conifer (3 in 4) and broadleaf
with forest floor, the gallery and bar willows broadleaf, stone birch, dwarf pine, alder and shrub thinned by mix
(more so beyond the woods, since every remote site is a likely home: best-of-10 farthest picks). Meadows on a 315 m
lattice of open ground, off the woods, the river plain and the hot ground, one in six on cinder, lava or snow; one
meadow site per tall-herb patch (Kamchatka meadowsweet, cow parsnip), four round the camp and two round the hut (the
corvids' ground). Sea, beach and cliff rows thinned outside the bay; the river's gravel bars and the mouth are beach
(gulls, wagtails, crows; note the tide weighting applies to them too), a raft of sea 18 m off each cape or sea
stack, and the stacks' ledges (`north.things()` kind `sea_stack`, when present) are cliff perches. Perches: the
footbridges' handrails, the hut's ridge, the camp's food-pole crossbar and clothes line, trail posts and the gauge
post are wire; driftwood and boulders are cliff. Nothing on fumaroles or sulfur. About 1340 of the sites; with the
fixed populations, ~33% of the non-starling birds live north of 1450 (23% before the North's own habitats, when
the map stopped at Y 2200). In the game the guessed tree sites are replaced by real crowns there too, so the
North's tree birds follow its real forests.

**The brook** (`tools/south.py`'s brook, docs/south.md; `bird_habitats_brook.py`, its own random stream, appended after
every other site so nothing else moves). Two kinds of its own, both ground (birds walk and peck there):

| Kind | Where | How it behaves |
|---|---|---|
| Brook | every 25-40 m along the valley's and the reedbed's reaches, a patch of 0.45 m on the inside of the bend, its middle 0.6 m from the water's edge (~20 sites); four stones on the ravine's bed edge | in the lee of its cut (not exposed to a gale); a bird walking there keeps to the patch (`OnPatch`), so it never wades into the stream (0.28 m deep in the valley); its edge holds a few birds, a bigger flock goes elsewhere; feeding there is worth more at first light (up to 2.5x at sunrise, from half an hour before it, easing off between one and a half and two and a half hours after) |
| Mouth | the fan where the brook crosses the beach: 2.5 m patches on both sides of the channel, 14 m and 6.5 m inland of the waterline (4 sites) | tidal like the beach (bare and rich at low water for the species that follow the tide, mostly given up at high water) and never chosen while the sea covers it; exposed; always among a group's candidates (a sample of 96 of ~7350 sites would hardly ever see four), and a small flock at most per patch |

The fishermen's shed by the mouth (`south.things()` `fisher_shed`) adds a Roof ridge, 3.2 m up along its front axis. Who
goes there (BirdEcology.cpp): the grey heron stalks the bends and the mouth (strongly at low water: it follows the tide),
white wagtails run on the stones and the mouth's sand, gulls loaf at the mouth and bathe there, swallows and martins hawk
low over the pools (drinking on the wing), rooks and jackdaws come down now and then to drink, the cormorant may dry its
wings on a roof (the shed's among them). The midday bath: the mouth for the big birds as much as the beach, half that for
the small; the brook's edges mostly for the small birds. Swallows and martins pick up nest mud at both. Nobody roosts
there. Kingfisher and dipper are queued for the bird models thread (new species, models first). A hot day's drinking
boost waits for the sim to know the temperature (it has none yet).

**Groups.** Every species lives in groups (rook flocks of 8-24, pairs of crows, single robins and thrushes) with a
home spread out from the other groups of its species (best-of-10 farthest picks), so birds are all over the map
and a fifth of the small birds' groups live near the club's door. A group picks its next site by its species'
taste for the kind (feeding, resting and roosting tastes differ), distance from home, how crowded it is,
whether bigger birds hold it and whether it was disturbed lately.

**The day.** From sunrise and sunset (ALyudSky's ephemeris at the game's date): asleep before each species'
wake time (thrushes and robins first, gulls late; the groups of a species leave the roost one after another over its
wake spread), a feeding peak in the morning, a rest at midday (with a bath at the water's edge and a long preen for
those that bathe), feeding again in the afternoon, a pre-roost gathering for the species that have one (rooks on a
field near the rookery, jackdaws on roofs, gulls on the beach, swallows on the wires), the last ~40 minutes on the
way to the roost, asleep after dark. Rooks, crows, jackdaws, gulls, starlings, wagtails and swallows sleep all
together at one communal roost (rooks in tall trees, gulls on the sea, starlings, wagtails and swallows in the reed,
up on the stems); the rest near home. Dawn song for the songbirds. Swifts, swallows and martins feed on the wing;
swifts sleep on the wing 400-700 m up; gulls soar now and then; cormorants dive, then stand drying their wings. The
tide (`ALyudSea::SeaLevel`, `FWorld::SeaZ`) moves gulls, crows, wagtails and starlings onto the sand it lays bare and
off it at high water; in winter (November-February) some species feed elsewhere (fieldfares and blackbirds on
berries in gardens, gulls in the town) and flock bigger, and blue tits roam with the great tits' flocks. Each
species' routine is in the table below.

**Starlings.** One species of the bird life like any other (ids, bodies near the camera, befriending, bird flight,
trust and saves, hawks), 1200 of them in late October in flocks of 20-80. They leave the reedbed behind the beach
(world_map `REEDBED`, the wettest runnels of the valley mouth, a `CommonReed` grass patch) 30 to 5 minutes before
sunrise, group after group, feed all day on the fields, the town's lawns and streets and the wrack on the beach, rest
on wires, roofs and trees, gather on wires and trees near the roost in the last half hour of the afternoon and fly to
it from 40 minutes before sunset. There they join one flock, the murmuration (`FMurmuration`, act `Murmur`): the
flocking of Dima's Murmuration demo (StarDisplay: 7 topological neighbours, separation, alignment, cohesion by
centrality, speed alignment, banked flight with lift and roll, 12% informed birds steering for a wandering goal,
turns started at the rim), flown in 1/25 s steps for every bird in it whatever its LOD. It wanders over the roost and
the land round it and may swing out over the sea along the coast, but never more than `FOptions::MurmurOffshore`
(250 m) from the shore (a firm turn back near 80% of it). The peregrine comes at dusk and stoops at the rim again and
again; each attack sends escape rolls neighbour to neighbour through the flock. From 4 minutes after sunset the birds
drop into the reed in waves (a bird follows its descending neighbours), are handed back to the bird life on the last
metres, chatter and fall asleep; by sunset + 30 minutes they are all down. `AStarlingMurmuration` is now only a
dev/test actor: in Lvl_Scene01 it stands down (`lyud.Starlings.Legacy 1` keeps it).

**Late swallows.** Barn swallows and sand martins have their months (April-September), but `species.json`
`stragglers` keeps a few on into the autumn (14 swallows leaving between 27 October and 5 November, 6 martins between
25 October and 2 November, each on its own day, out of sight). They hawk low over the meadows, the reed and the water,
sit in rows on the Academgorodok's wires (a body and a half apart, ~13 cm for a swallow, all facing the same way)
and sleep in the reed. Stragglers' homes are always picked near the club (`FocusShare`), never on a far coast. Swifts keep their months (none in October). With `lyud.Birds.Migration 0` every species stays,
in full numbers.

**Each other.** A bigger bird walking up makes a smaller one give way; gulls and crows chase a bird that found
something big; a sparrowhawk (2) and a peregrine (1) hunt now and then: everything small near the attack
flushes into cover, and tits, crows, fieldfares, blackbirds and swallows mob the hawk on its perch until it
leaves. When one bird flushes in fright its whole group goes up (a wave over ~0.1-0.5 s) and other birds near
it are startled.

**The crow family** has a mind of its own on top of all this (needs, stores, a bond or a grudge toward the player) and
carries real things about: see docs/corvids.md.

**The player.** Each bird sees the player within its sight range and field of view (with a line-of-sight
trace near the camera) and hears footsteps (running 25 m, walking 10 m, crouching 2.5 m). The danger is
`FleeDistance × threat`, where 1 is a person walking straight at the bird looking at it: running, walking at
it, staring at it, sharp view turns (> 100°/s) and fast hand moves raise it, crouching lowers it (never below
0.35: a rook isn't fooled by a crouch), keeping still makes it fade (habituation over ~8 s), and trust shrinks
it. The bird goes through stages the player can read: **notice** (its head comes round), **turn**,
**watch** (it stops feeding; uneasy or curious), **call**, a nervous step away when the player is almost too
close, then **flee** away from the player (never past them). Flight distances when walked at:
house sparrow ~4 m, town pigeon ~2 m, robin ~3 m, great tit ~5 m, gulls ~20 m, rook and crow ~28 m.

**Befriending.** While the player holds food out (`SetOffer`), stays low and still and the bird has noticed
them, its trust grows at its species' tameness (robins and tits fast, pigeons and sparrows soon, rooks
hardly). Once trust passes 0.55, the player has kept still a while and it is hungry, the boldest such bird
flies to the palm (`OnBirdApproach`), lands on it and pecks (`OnBirdEat` at the first peck). Moving the hand
fast, a sharp view turn or standing up and walking flushes it. Trust is per bird and saved.

## Daily routines

| Species | Wakes (min from sunrise) | Groups leave over | Feeds | Rests | Before the night | Roost (min from sunset) | Midday bath | Other | Winter |
|---|---|---|---|---|---|---|---|---|---|
| Rook | -25 | 20 min | fields, beach, street; drinks at the brook | crowns, wires, roofs | gathers on a field near the rookery, 50 min | rookery in tall trees (communal), +5 | rarely | mobs hawks | town refuse too, flocks ×1.5 |
| Hooded crow | -20 | 15 | beach (low tide), fields, streets | conifers, roofs, tower | tall trees, 30 min | conifers (communal), 0 | sometimes | steals food, mobs | ×1 |
| Jackdaw | -20 | 15 | fields, streets; drinks at the brook | roofs, tower | chatters on roofs and the tower, 30 min | church tower (communal), +10 | sometimes | steals, mobs | flocks ×1.4 |
| Magpie | -15 | 5 | fields, streets, gardens | gardens | — | gardens, -5 | yes | steals, mobs | — |
| Feral pigeon | 0 | 10 | streets | roofs, tower, wires | roofs, 15 min | tower, roofs, -5 | often | tame | — |
| Wood pigeon | -10 | 15 | fields, gardens, forest floor | crowns, wires | conifers, 15 min | conifers, -10 | sometimes | — | fields, flocks ×2 |
| Herring gull | -30 | 30 | sea, beach (tide), street | roofs, beach, sea, the brook's mouth | on the beach, 40 min | on the sea (communal), +20 | often | soars, steals | — |
| Black-headed gull | -30 | 30 | fields, beach (tide), sea, street | beach, sea, wires, the brook's mouth | on the beach, 40 min | on the sea (communal), +15 | often | soars, steals | the town's streets, flocks ×1.3 |
| Common gull | -30 | 30 | fields, beach (tide), sea | beach, sea, roofs, the brook's mouth | on the beach, 40 min | on the sea (communal), +15 | often | soars, steals | — |
| Cormorant | -10 | 20 | the sea (dives) | beach, cliff, a roof (the fishermen's shed): stands drying its wings | on the beach, 20 min | beach (communal), 0 | — | — | — |
| Mute swan | -20 | 10 | sea, the reed's edge | beach, sea | — | on the water, +10 | sometimes | — | — |
| Great tit | -15 | 5 | gardens, crowns | gardens, crowns | — | broadleaf crowns, -20 | often | dawn song, mobs | gardens and feeders, flocks ×1.5 (the core of mixed flocks) |
| Blue tit | -15 | 5 | gardens, crowns, reed | gardens, reed | — | broadleaf crowns, -20 | often | mobs | roams with the great tits, ×1.5 |
| Goldfinch | -5 | 10 | fields (seed heads), gardens | crowns, wires | crowns and wires, 10 min | conifers, -20 | often | — | gardens, fields, reed; ×1.5 |
| Chaffinch | -15 | 10 | forest floor, fields | crowns | — | conifers, -20 | sometimes | dawn song | fields, flocks ×2 |
| Bullfinch | -5 | 10 | gardens, crowns | gardens | — | conifers, -20 | sometimes | — | berries |
| Waxwing | 0 | 10 | gardens (berries) | crowns, wires | crowns, wires, 10 min | conifers, -20 | rarely | — | gardens only, ×1.5 |
| White wagtail | 0 | 10 | beach and the brook's mouth (tide), the brook's stones, streets, fields | roofs, wires, the brook's stones | gathers on roofs, 20 min | the reed (communal), -10 | often | mobs | (migrant) |
| House sparrow | -10 | 5 | streets, gardens | gardens, roofs | gardens, 15 min | roofs, gardens, -20 | dust and water baths, often | — | flocks ×1.3 |
| Tree sparrow | -10 | 5 | fields, gardens | crowns, wires | gardens, 15 min | gardens, -20 | often | — | fields, ×1.5 |
| Starling | -30 | 25 | fields, town lawns and streets, beach wrack (tide) | wires, roofs, crowns | wires and trees near the roost, 35 min | **the murmuration** from -40, then the reedbed (communal), down by +30 | sometimes | mobs | — |
| Song thrush | -40 | 10 | forest floor, gardens | crowns | — | conifers, 0 | sometimes | dawn song | — |
| Fieldfare | -10 | 15 | fields, gardens | crowns | crowns, 15 min | conifers, -10 | rarely | mobs | berries in gardens, ×1.5 |
| Blackbird | -40 | 10 | gardens, forest floor | gardens, crowns | — | conifers, gardens, +15 | often | dawn and dusk song, mobs | gardens, forest floor |
| Robin | -45 | 5 | forest floor, gardens | crowns, gardens | — | crowns, +20 | often | dawn song, mobs, very tame | — |
| Common swift | +10 | 10 | hawks high over streets, fields, sea | tower, cliff | screams round the tower, 20 min | **sleeps on the wing** 400-700 m up | — | clings, never perches | (away) |
| Barn swallow | 0 | 10 | hawks low over fields, reed, water, the brook's pools | wires, roofs | in rows on the wires, 40 min | the reed (communal), -10 | — | mobs | (away; October stragglers) |
| Sand martin | 0 | 10 | hawks over the sea, beach, reed, the brook and its mouth | wires, cliff | on the wires, 30 min | the reed (communal), -10 | — | mobs | (away; October stragglers) |
| Sparrowhawk | 0 | — | hunts gardens, streets | conifers | — | conifers, -10 | — | hunts small birds | — |
| Peregrine | 0 | — | hunts over the town, beach, sea | tower, cliff | — | tower, cliff, +25 (hunts the murmuration at dusk) | — | stoops | — |

| White-tailed eagle | +10 | — | the sea, the beach, the reed (fish, waterbirds, carrion) | the cliff, conifers | — | conifers, -10 | — | soars on the cliff wind, steals from gulls | — |
| Golden eagle | +15 | — | fields, the cliff | the cliff, conifers | — | the cliff, -15 | — | soars wide and high (for the mountains to come) | — |
| Common buzzard | +20 | — | fields (voles, worms) | wires, posts, crowns | — | conifers, -20 | — | soars, sits long on a lookout | — |
| Raven | -10 | 5 | the beach, fields, the cliff | the cliff, conifers, tower | — | conifers, 0 | rarely | steals, mobs, plays in a gale | — |
| Jay | -15 | 10 | oaks, the forest floor, gardens | broadleaf, conifers | — | conifers, -10 | sometimes | buries acorns all autumn (docs/corvids.md) | oaks, gardens |
| Nutcracker | -10 | 10 | spruces, the forest floor, gardens | conifers | — | conifers, -15 | sometimes | hides hazelnuts and cones far off, very tame | conifers, gardens |
| Carrion crow | -20 | 15 | beach (low tide), fields, streets | conifers, roofs, tower | tall trees, 30 min | conifers (with the hooded crows), 0 | sometimes | as the hooded crow | as the hooded crow |
| Grey heron | -20 | 10 | the reed, the brook's mouth and the sand at low tide, the brook's bends (most at dawn) | conifers, the reed | — | conifers (communal heronry), +10 | — | stalks the waterline | — |
| Black-browed albatross | 0 | — | the sea | on the sea | — | on the sea, +30 | — | a lost wanderer: sits on the sea in a calm, soars low over the waves in a blow | — |

## Wind

The bird life gets the weather's mean wind and gustiness (`ULyudWindSubsystem`) every frame (`FWorld::Wind`, `Gustiness`),
and every species its sprint and wind limit from `BirdBio.cpp` (docs/bird_flight.md "Flying qualities").

- **Flying birds move with the air.** A bird crabs so its track holds the course, flies faster into a headwind (up to its
  sprint) and rides a tailwind; the wind is weaker low down (over the ground, the sea or a wood's canopy). Gusts toss light
  birds about, hardly heavy ones. A bird that can't make way drops to just over the ground or the waves, and if that doesn't
  help it gives up the trip for the nearest shelter, rather downwind (`ShelterNear`).
- **A gale keeps the small birds in the lee.** Above about 0.6 of its wind limit a species leaves the open (fields, wires,
  roofs, the beach, the tower) for crowns, hedges, gardens, the reed and the streets, flies low, goes only short hops and
  sits tight longer. In a 17 m/s gale the share of small birds out in the open falls from about half to under a tenth.
- **The soarers want the wind.** Gulls, the eagles and the buzzard go up to circle more often the windier it is, and
  prefer the cliff, the beach and the sea; the albatross barely flies in a calm and soars low over the waves in a blow.
- Escapes are near the sprint, a hawk's chase at its sprint.

`tools/birdsim/run.sh test` checks it (BIRD_ONLY=wind for the gale alone; BIRD_WIND_ACTS=1 prints what everybody is doing).

## Weather

What the birds do about rain, gusts and a steady wind (BirdSim.cpp "the weather"; `FBird::Weather` holds an
`EWeathering` for the game's pose). All of it is the model's; the game already fills `Rain`, `Wind` and `Gustiness`.

- **Rain sends the small land birds under cover.** `RainStress(species)` is 0 below 0.5 mm/h and full from 4 mm/h
  (whole for birds under 30 cm, 0.6 up to 60 cm, 0.3 for the big ones), and always 0 for the gulls, everything that
  rests or feeds on the sea, the hawks and the swallows, swifts and martins. A site under the open sky (the exposed
  kinds and the street) is worth up to 85% less to a species that minds, one under leaves, needles, a hedge or reeds
  up to 2.2 times more, so the flocks drift into cover as they move (nobody is teleported). Under cover in the rain
  a bird mostly sits tight between its moves (`Hunched`). On the map in 6 mm/h the 22 species that mind go from 925 of
  1751 under the open sky to 256; half an hour after a shower starts over a dry morning 341 are left out.
- **A gust is sat out.** `GustAt(bird)` is the mean wind with gusts and lulls a few seconds long that sweep over the
  land (birds side by side feel the same one). On a perch in the open, when the gust passes 0.7 of the species' wind
  limit, a bird that would have flitted crouches and waits (`Crouched`, `GustHolds`) and goes in the lull. The soarers
  never mind. Sparrows on a roof ridge in a gusty 5 m/s: 700 flits in a quarter of an hour, none into a gust, crouched
  an eighth of the time.
- **Heads to the wind.** From 5 m/s a bird sitting in the open (not on the sea, not one watching the hero) turns into
  the wind at 1.5 rad/s, each up to 14 degrees off the line; on a wire they sit square across it on the side the wind
  comes from. Under cover they sit as they like. On the map at 8 m/s 210 of 212 birds sitting in the open face it.
- **Gulls ride the cliff's updraft.** `CliffOut(site)` is the way a cliff's face looks (from the ground's grid),
  `RidgeLift` the wind blowing onto it (none under 4 m/s, full from 9), `RidgeNear` the nearest such cliff. A gull that
  goes up to soar within 300 m of one does not circle: it beats some 50 m up and down the rim, 3 to 9 m out from the
  face and 4 to 14 m over the rim (`Ridge`), twice as long as a circling spell, its body turned into the wind while it
  slides along (the heading of its flight through the air). From the beach it climbs out in front of the face first.
  With the wind off the land, or a light air, nobody rides and they circle as before. In a 9 m/s onshore wind some
  twenty gulls hang along the club's cliff at any moment.

**Owed on the Mac**: `BodyState` showing `Hunched` (fluffed, head drawn in) and `Crouched` (low on the perch) with poses
of their own (the animations thread; until then they look like any sitting bird), and a look at the gulls on the cliff.

Checks: `BIRD_ONLY=weather` (tools/birdsim/weather_test.cpp, 18 checks: rain on the map and a shower coming on, gusts
on a roof, facing on a beach, in a crown, on a wire and on the map, the updraft with the wind on, off and light).

## LOD and cost

Birds within 40 m of the camera think every frame (perception with line of sight, each other, the hand),
within 160 m every 0.12 s, within 500 m every 0.5 s and move in 0.1 s steps, beyond that every 2 s in 0.5 s
steps. Positions in between are extrapolated for drawing. Drawn: instanced static poses (one component per
species and pose), each bird only within `lyud.Birds.DrawDistance` of its own lengths (700; the graphics levels'
View distance scales it), kept at least ~1.2 px. The nearest 12 birds within 25 m become the species thread's
animated `ABirdActor` bodies when the species has a skeletal mesh. Of the ~500 pose components (species x pose x
plumage) most are empty at any moment: each is registered hidden and `ABirdLifeRenderer::Sync` shows it when its
first bird comes and hides it after 2 s without one (toggled only on the change; a hidden component is out of the
scene: no frustum or occlusion test, no main or shadow-view pass, so no CastShadow toggle is needed). Spare
instances are parked at zero scale at one of the pose's birds, not at the world origin, so a pose's bounds cover
its birds only. A pose that wants far fewer instances than it holds for 15 s gives the spare ones back. (The feed branch of 2026-11-01 also drew far
birds as cheap silhouettes with a "Birds in the distance" setting; that part was left out when it was merged on
2026-11-27, because main's renderer and graphics settings had moved on: redo it against them, with a bench.)

Flying birds near the camera swerve round the player and the people walking about (their bodies, the nearest 24 within
80 m, refreshed four times a second) and the cats and dogs (`AvoidBodies`: a capsule each, the part of the flight
toward it taken off, a push out sideways; a bird coming to the palm keeps off the body only). `lyud.Birds.Avoid 0`
for A/B; the report counts bird-steps inside the player ("through the player N").

Perches near the camera are real (`FWorld::Perch`, BirdLife.cpp with `FBirdPerches::FindNear`): a crown spot is a
random point in the crown's volume, which between bare November twigs is air, so before a bird flies to a perch within
60 m (and when the camera comes to a bird already sitting) it is moved onto the nearest branch of the drawn tree's own
skeleton that its feet can hold (or the roof or rail under it, by a short trace); nothing there and the bird goes to
another spot, its group's place or the ground, and the place is given up for half an hour. A bird stopped mid-flight
by something else is checked again where it sits. One tree's skeleton is built a frame at most (48 kept). The cable
car's ropes from bird_habitats.py are dropped at the start (the line was rebuilt and a haul rope runs all day).
`lyud.Birds.PerchCheck 0` for A/B; `lyud.Birds.PerchAudit [m]` lists the birds sitting near the camera with nothing under
their feet (BIRDPERCH). Outside the engine a day of 1083 birds costs 0.014 ms a step
(camera at the door).

## API (for befriending and bird flight)

`UBirdLifeSubsystem::Get(World)`: `SetOffer(Palm, Food, bOn)` every frame while food is held out;
`GetBird(Id, Info)` (species, location, velocity, head direction, activity, alertness, trust, body actor);
`FindBirdsNear(Location, Radius)`; `ClaimBird(Id)` / `SetClaimedBirdLocation` / `ReleaseBird(Id)` for flying
as a bird (other birds keep seeing it, and don't fear the player while they are a bird); `Scare`,
`AddPlayerThreat`; delegates `OnBirdNotice/Turn/Watch/Call/Approach/Eat/Flee(int32 BirdId)`.

## Console

`lyud.Birds 0|1` (off removes them at once; for A/B in one benchmark process), `lyud.Birds.Population`,
`lyud.Birds.Migration` (1, the default: species away this month per species.json months are not created, so no
swifts, swallows or martins in October; 0 keeps everybody), `lyud.Birds.Bodies`, `lyud.Birds.DrawDistance`,
`lyud.Birds.Report`, `lyud.Birds.Scare [m]`, `lyud.Birds.DumpDay <hour> <hours> [csv]`, `lyud.Birds.AnyMap 1`,
`lyud.Birds.SpawnNear <Species> [x y z]` (a calm test bird that keeps to its spot, any level), `lyud.Birds.Time <h> [m]`,
`lyud.Birds.IgnorePlayer 1`, `lyud.Birds.TestRun <from x y z> <to x y> <cm/s> <s>` (tests). `lyud.Wires 0` leaves the
Academgorodok's power lines down (read at the start); `lyud.Academ 0` hides them with the ensemble.

Drawing without popping (the renderer, ABirdLifeRenderer::Draw): a bird shrinks to nothing over the last quarter of its
draw range instead of being cut at ~1.2 px; a
murmurating bird's range eases between 1x and 8x over ~10 s; a bird with a body keeps it to 30 m and against newcomers
up to 5 m nearer (bodies are posed at once and the instance stays one more frame); late stragglers never leave from
the near ring. `lyud.Birds.Steady 0` brings back the old hard cuts for A/B; the report ends with `pops N, body spawns
N releases N` and the last pops with their reasons. Check: `STARTEST_ONLY=pop unreal/scripts/test_starlings.sh`
(walks past the swallows' wires at dusk, a feeding starling flock and the wires at noon, both ways; POPCHECK ok/FAIL).

A flushed bird looks for cover in trees, gardens and reed, never on a feeder's tray. The peregrine gives up a chase
when its plan turns to the night roost.

After a fright a bird stays watchful for 45-90 s (its alertness fades over ~45 s instead of ~7) and its group keeps
away from the danger, or from the player wherever they are, for one to two minutes.

## Checks

- `tools/birdsim/run.sh test`: flight distances by species and gait, the befriending sequence (notice, turn,
  watch, approach, eat, no flush), sharp turns scare with a warning first, a runner makes a rook fly away, a
  pigeon flock goes up together; the routines: the starlings' murmuration (one flock, within the coastal strip,
  over its roost, escape waves from the peregrine, everybody asleep in the reed by dusk + 1 h, out in waves before
  sunrise, feeding on fields and in town by mid-morning), October's swallows (stragglers, hawking, rows on the wires
  no closer than 10 cm, asleep in the reed, gone by 6 November), gulls on the beach at low tide, rooks' pre-roost
  gathering, swifts asleep on the wing. `BIRD_ONLY=routines` (or `murm`) runs only those; the murmuration's cost
  is printed (~0.1 ms a frame for 1200 birds). The brook (`BIRD_ONLY=brook`): a heron stands at the mouth at low
  tide and not at high water, no bird stands in the brook's water (`Content/South/south.json` "brook" "water") or in
  the sea over the mouth's fan, wagtails and the heron use the brook, nobody roosts there, and the night's roosts are as
  without the brook's sites (all asleep, every communal roost full).
  The bird world is deterministic on one platform only: rounding differs between Linux x86-64 and the Mac (which
  fuses multiply-adds), and after a few thousand steps the flocks are elsewhere. A check must hold in every such
  world, so it measures what the behaviour does over time (the mean number of gulls on the sand over an hour, not
  the number at one moment). To see a second and a third world on Linux, build with
  `-march=haswell -ffp-contract=on` and `-ffp-contract=fast` added to run.sh's clang line; a check that passes in
  one and fails in another is either a knife-edge or, more often, a real fault that needs the right moment (a hawk
  still attacking at its bedtime, the last starling in the air with no neighbour to follow down).
- `tools/birdsim/run.sh day && python3 tools/birdsim/render_birds.py`: `Saved/BirdSim/birds_day_map.png`
  (the map at eight hours, a dot per bird in its species' colour) and `birds_day_acts.png` (what they do
  over the day).
- `unreal/scripts/test_birds.sh`: the same in the game, offscreen, plus screenshots and a flush test.
