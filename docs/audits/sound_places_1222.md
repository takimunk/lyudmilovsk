## Outdoors (branch `sound-places-b-1222`): the coast, the promenade, the market, the wood and the pier by place

How it was walked: in code (`ULyudSoundscapeSubsystem`, `AmbienceDSP`/`AmbienceWeather`, `SoundscapeDay.h`, the brook's
`ALyudNorthRiver`, the far one-shots, the music's moods) and through `tools/audiosim/run.sh places` (new; `day.cpp`):
ten outdoor places at 9, 13, 20 and 0:30 h on six of the weather engine's own days (clear summer 3 Aug, a summer
thunderstorm 31 Jul, rain 22 Oct, fog/drizzle 5 Jun, clear winter 2 Feb, snow 2 Jan), each with the hero walking (a step
each 0.55 s). Places, map metres: the promenade (125, 900), the town's beach below it (150, 1000), the pier's head
(300, 905), the market shell (-65, 858), the Aton coast's plank bridge (-207, 323), its boardwalk through the reeds
(10, 260), the brook's mouth on the beach (118, 247), the belvedere's meadow (27, 190), the upland wood's edge (-150, -120)
and deep in it (-350, -350). Levels are dBFS RMS of the bed (the steps are transients: their RMS under-reads them by
~6-10 dB against a steady bed). Nothing was heard in the engine.

### Findings, most audible first (old -> new; fixed on this branch unless it says open)

1. **Every outdoor step was the weather's "earth".** The bed's footstep voice knew snow, slush, puddles, ice and dry or
   wet earth, and indoors the room's floor; outdoors nothing knew what the ground was: the promenade's concrete slabs,
   the pier's concrete deck, the Aton coast's boardwalk and plank bridge, the beach's sand, the wood's needles, the
   belvedere's meadow all padded like a dirt track. Now `UpdateGround` (10 Hz, no trace of its own: the character
   movement's `CurrentFloor`) and `Day::GroundOf`: the town's paving blocks by their skin
   (`ALyudPublicSpaces::GetBlockSkin`: the promenade's slabs, the square, granite steps -> paving, the park's paths ->
   gravel), wooden things by their part's or mesh's name (boardwalk, plank, board, jetty, deck, belvedere, bird hide),
   anything else built -> paving; the land by `ULyudTerrainMask` (forest floor -> litter, meadow grass -> grass, dune
   grass or bare ground within 2.5 m of high water -> sand, under the hour's wet line -> wet sand), else earth. Seven
   new step voices in `AmbienceWeather.cpp` (paving's heel click and grit, gravel's coarse crunch and pebble ring, dry
   sand's hiss without a heel, wet sand's dull thud, the wood's pad with twig snaps and dry-leaf crackle in autumn,
   grass brushing the shoe); snow, slush, ice and puddles still win, the rain soaks sand, grass and litter. Each sits
   within 0.6..1.2 of the earth's level (`ground_steps`: earth 0.0053, boards 0.0043, paving 0.0052, gravel 0.0058, dry
   sand 0.0034, wet sand 0.0034, litter 0.0064, grass 0.0041 RMS), paving the brightest (50% over 2 kHz, sand 11%).
2. **Field crickets sang a full meadow chorus deep in the upland's pine wood** (the chorus knew the season, the dark,
   the wind and the water, not the trees): 1.0 of the chorus under closed crowns on every warm summer night. Now
   `FDayInput::Canopy` (the near conifers + half the broadleaves in leaf): ~0.15 under a closed canopy, the meadows
   (the belvedere, the boardwalk, the brook) unchanged at 1.0.
3. **The music on the pier's head was "day", not "sea"**: over the water the surf is where the waves break, ~150 m
   behind toward the beach, so "within 60 m of the surf" never held on the pier (or a boat). Now over the water the mood
   is the sea's (`places`: the pier at 9 h in summer and in a storm's lull, "day" -> "sea").
4. **The promenade on a summer evening and the market in the morning had no people.** The bed, the far town's murmur
   (one 20 s loop, the same everywhere in town) and the fountain; the evening stroll of `prom_evening` (the benches
   full, families to the pier and back) and the market's buyers were silent. Now `UpdateCrowds`: the weekend fair's
   wordless crowd (`wfair_crowd`, two procedural takes: voices near and far, laughs, feet on paving), quieter than the
   fair's lane (0.28 / 0.32 against its 0.4..0.65), from the nearest point of the promenade's walk while `prom_evening`
   holds (to short of the fair's lane, which has its own), and at the market shell 7-14 h (`Day::MarketCrowd`: weekends
   full, weekdays half, -40% in winter, -50% in heavy rain; never more than 0.08 in five minutes). One component each,
   faded 4 s from a random point of the take, gone ~80 m off (the near attenuation): near/far contrast with the murmur.
5. **The brook was heard 70 m off and never froze.** It is the North river's actor with the river's loop (the stand-in
   `sail_hull_chuckle` until `north_river` is made): full within 6 m and heard to 70 m, so the boardwalk 60 m off and the
   bird hide heard the brook as if beside it; in a January frost the reed reach chuckled on. Now half the reach for the
   brook (full within 3 m, gone by ~35 m) and its slow reaches muffled under ice from -2 to -9 C (the ravine's riffles
   keep 40-70% of their voice).
6. **Checked and fine.** No silent place-hour (the quietest: the deep wood on a still summer morning, -61 dBFS, the
   steps +14 dB over it, the leaves and far surf under); the surf comes up smoothly down to the beach (round 3); the far
   one-shots (buoy, ships, the dogs) at most six of a take an hour; the crickets not on the pier or the wet sand; the
   steps drown in a storm or a gale on the pier (-15..-22 dB under the bed), as they would; winter's still days put
   the steps on the snow 5-17 dB over the bed (the squeak at -8 C and under) - right for a frosty hush.

Open: the town's far murmur is the loudest thing at the market and on the promenade on a still day (-39.5 at 13 h over
a -45 bed) and is one 20 s take: takes of its own for morning traffic and evening voices (Dima's) would help; the
brook's own `north_river` take is not made (the stand-in is a dinghy's hull chuckle); the reed's frogs and the orchard's
bees (`sound_points.json`) are data only, their takes not made; the promenade crowd follows `prom_evening` only (a hot
day's beach crowd is the murmur's); the sea within 60 m of the promenade comes and goes with the tide (the music's
"sea" mood at high water, "day" at low); the ground is not read from the pier's or the boats' materials, only names.

### The places through the day (`tools/audiosim/run.sh places`, after the fixes)

**promenade** (bed dBFS and its loudest layer; the steps' ground and how far over the bed; crickets, crowd, the town's murmur dBFS; the music's mood)

| day | 9 h | 13 h | 20 h | 0:30 |
|---|---|---|---|---|
| clear_summer | -39.8 surf; paving -5.4; town -46.4; sea | -40.7 wind; paving -4.6; town -41.9; day | -55.0 leav; paving +9.7; crowd 0.28, town -46.4; dusk | -47.9 cric; paving +2.6; crickets 1.00, town -59.5; night |
| storm_summer | -35.0 wind; wet paving -15.1; town -46.6; day | -31.8 wind; wet paving -18.4; town -43.7; storm | -35.3 surf; wet paving -14.7; crowd 0.28, town -46.4; dusk | -38.9 wind; wet paving -11.1; crickets 0.95, town -56.1; night |
| rain_autumn | -36.9 wind; wet paving -13.3; town -43.2; rain | -33.5 wind; wet paving -16.7; town -41.1; rain | -34.5 wind; wet paving -15.4; town -46.0; night | -37.0 wind; wet paving -12.9; town -66.2; night |
| fog_spring | -32.7 surf; wet paving -17.5; town -48.8; rain | -33.3 wind; wet paving -16.9; town -43.8; rain | -35.4 surf; wet paving -14.8; town -48.8; rain | -40.2 surf; wet paving -9.7; town -61.6; night |
| clear_winter | -49.0 surf; snow +6.8; town -42.5; dawn | -47.5 surf; snow +5.5; town -41.6; day | -44.8 surf; snow +2.7; town -45.4; snow | -48.4 surf; snow squeak +10.1; town -66.5; snow |
| snow_winter | -37.8 wind; snow -9.4; town -40.8; snow | -32.1 wind; snow -15.2; town -44.0; snow | -35.3 wind; snow -11.8; town -42.6; snow | -36.1 wind; snow -11.0; town -67.9; snow |

**town_beach** (bed dBFS and its loudest layer; the steps' ground and how far over the bed; crickets, crowd, the town's murmur dBFS; the music's mood)

| day | 9 h | 13 h | 20 h | 0:30 |
|---|---|---|---|---|
| clear_summer | -35.9 surf; sand -12.9; town -46.4; sea | -40.2 wind; sand -8.6; town -42.8; day | -53.4 surf; sand +4.7; town -46.4; dusk | -48.2 cric; sand -0.6; crickets 1.00, town -60.4; night |
| storm_summer | -34.2 wind; wet sand -12.9; town -47.4; day | -31.3 wind; wet sand -15.8; town -44.3; storm | -33.5 surf; wet sand -13.6; town -46.4; dusk | -38.6 wind; wet sand -8.4; crickets 0.95, town -56.7; night |
| rain_autumn | -36.0 wind; wet sand -11.1; town -44.1; rain | -32.7 wind; wet sand -14.3; town -41.8; rain | -33.3 wind; wet sand -13.7; town -46.4; night | -36.3 wind; wet sand -10.8; town -66.9; night |
| fog_spring | -30.3 surf; wet sand -16.8; town -48.8; rain | -32.7 wind; wet sand -14.4; town -44.6; rain | -32.9 surf; wet sand -14.1; town -48.8; rain | -39.4 surf; wet sand -7.7; town -62.5; night |
| clear_winter | -47.8 surf; snow +5.7; town -43.4; dawn | -46.4 surf; snow +4.4; town -42.4; day | -43.4 surf; snow +1.2; town -46.1; snow | -47.3 surf; snow squeak +9.0; town -67.1; snow |
| snow_winter | -36.6 wind; snow -10.5; town -41.4; snow | -30.8 wind; snow -16.7; town -45.0; snow | -34.1 wind; snow -12.8; town -43.6; snow | -34.8 wind; snow -12.6; town -68.7; snow |

**pier_head** (bed dBFS and its loudest layer; the steps' ground and how far over the bed; crickets, crowd, the town's murmur dBFS; the music's mood)

| day | 9 h | 13 h | 20 h | 0:30 |
|---|---|---|---|---|
| clear_summer | -38.1 surf; paving -7.2; town -45.3; sea (day) | -34.6 surf; paving -10.6; town -46.4; sea | -45.9 surf; paving +0.7; town -45.7; dusk | -48.9 surf; paving +3.6; town -62.1; night |
| storm_summer | -28.3 surf; wet paving -21.9; town -47.9; sea | -29.4 wind; wet paving -20.8; town -49.3; storm | -32.2 surf; wet paving -18.0; town -46.4; dusk | -35.8 wind; wet paving -14.4; crickets 0.95, town -61.7; night |
| rain_autumn | -29.1 surf; wet paving -21.0; town -46.5; rain | -30.0 wind; wet paving -20.2; town -46.4; rain | -27.3 surf; wet paving -22.9; town -46.4; night | -33.4 wind; wet paving -16.8; town -71.8; night |
| fog_spring | -32.2 surf; wet paving -18.0; town -48.8; rain | -28.7 surf; wet paving -21.5; town -48.0; rain | -32.0 surf; wet paving -18.2; town -48.8; rain | -31.0 surf; wet paving -19.2; town -63.9; night |
| clear_winter | -38.9 surf; snow -3.2; town -46.7; dawn | -40.4 surf; snow -1.7; town -46.4; sea | -36.3 surf; snow -5.9; town -46.6; snow | -42.2 surf; snow squeak +3.9; town -72.1; snow |
| snow_winter | -33.6 wind; snow -13.9; town -46.3; snow | -25.6 surf; snow -22.0; town -46.5; snow | -29.1 surf; snow -18.2; town -46.4; snow | -30.7 surf; snow -16.4; town -72.2; snow |

**market** (bed dBFS and its loudest layer; the steps' ground and how far over the bed; crickets, crowd, the town's murmur dBFS; the music's mood)

| day | 9 h | 13 h | 20 h | 0:30 |
|---|---|---|---|---|
| clear_summer | -48.4 leav; paving +3.2; crowd 0.16, town -41.7; day | -45.6 leav; paving +0.3; crowd 0.12, town -39.5; day | -56.8 leav; paving +11.5; town -41.0; dusk | -47.7 cric; paving +2.4; crickets 1.00, town -55.1; night |
| storm_summer | -41.6 leav; wet paving -8.4; crowd 0.32, town -41.2; day | -34.9 rain; wet paving -15.3; crowd 0.16, town -42.7; storm | -43.4 surf; wet paving -6.5; town -41.0; dusk | -42.6 leav; wet paving -7.3; crickets 0.95, town -55.1; night |
| rain_autumn | -41.2 leav; wet paving -8.9; crowd 0.16, town -39.5; rain | -39.6 leav; wet paving -10.6; crowd 0.12, town -39.5; rain | -41.0 leav; wet paving -8.9; town -40.1; night | -42.8 leav; wet paving -7.1; town -65.2; night |
| fog_spring | -41.2 surf; wet paving -8.8; crowd 0.32, town -44.1; rain | -39.6 leav; wet paving -10.4; crowd 0.24, town -41.1; rain | -42.2 surf; wet paving -7.7; town -43.3; rain | -45.8 leav; wet paving -4.1; town -57.0; night |
| clear_winter | -54.7 surf; snow +12.6; crowd 0.10, town -39.8; dawn | -54.0 surf; snow +11.9; crowd 0.07, town -39.5; day | -52.0 surf; snow +9.8; town -39.9; snow | -54.5 surf; snow squeak +16.2; town -65.3; snow |
| snow_winter | -45.9 wind; snow -1.3; crowd 0.19, town -39.5; snow | -40.6 wind; snow -6.5; crowd 0.14, town -39.5; snow | -43.7 wind; snow -3.8; town -39.5; snow | -44.4 wind; snow -3.2; town -65.2; snow |

**brook_bridge** (bed dBFS and its loudest layer; the steps' ground and how far over the bed; crickets, crowd, the town's murmur dBFS; the music's mood)

| day | 9 h | 13 h | 20 h | 0:30 |
|---|---|---|---|---|
| clear_summer | -43.2 leav; boards -4.6; town -39.5; day | -39.1 leav; boards -8.6; town -39.5; day | -48.4 leav; boards +0.7; town -39.5; dusk | -45.5 leav; boards -2.3; crickets 1.00, town -55.1; night |
| storm_summer | -36.2 leav; boards -11.5; town -41.0; day | -32.2 leav; boards -15.6; town -42.7; storm | -38.9 leav; boards -8.0; town -39.5; dusk | -37.8 leav; boards -9.0; crickets 0.95, town -55.1; night |
| rain_autumn | -36.7 leav; boards -11.0; town -39.5; rain | -34.4 leav; boards -13.4; town -39.5; rain | -36.2 leav; boards -10.7; town -39.5; night | -37.0 leav; boards -9.9; town -65.2; night |
| fog_spring | -37.6 leav; boards -10.0; town -41.9; rain | -34.6 leav; boards -13.1; town -41.1; rain | -38.6 leav; boards -9.1; town -41.9; rain | -40.0 leav; boards -6.9; town -57.0; night |
| clear_winter | -57.0 surf; snow +14.8; town -39.8; dawn | -55.4 surf; snow +13.3; town -39.5; day | -54.3 surf; snow +12.2; town -39.6; snow | -55.9 surf; snow squeak +17.6; town -65.3; snow |
| snow_winter | -44.8 wind; snow -2.4; town -39.5; snow | -39.3 wind; snow -7.8; town -39.5; snow | -42.5 wind; snow -4.9; town -39.5; snow | -43.3 wind; snow -4.3; town -65.2; snow |

**boardwalk** (bed dBFS and its loudest layer; the steps' ground and how far over the bed; crickets, crowd, the town's murmur dBFS; the music's mood)

| day | 9 h | 13 h | 20 h | 0:30 |
|---|---|---|---|---|
| clear_summer | -46.2 surf; boards -1.5; town -44.4; day | -42.8 wind; boards -4.9; town -39.6; day | -59.4 leav; boards +11.6; town -43.6; dusk | -48.2 cric; boards +0.4; crickets 1.00, town -56.0; night |
| storm_summer | -37.5 wind; boards -10.3; town -42.6; day | -32.7 wind; boards -15.0; town -42.7; storm | -40.4 surf; boards -7.4; town -43.5; dusk | -40.7 wind; boards -7.1; crickets 0.95, town -55.2; night |
| rain_autumn | -38.5 wind; boards -9.2; town -40.0; rain | -35.1 wind; boards -12.7; town -39.5; rain | -37.2 wind; boards -10.5; town -42.0; night | -38.8 wind; boards -8.9; town -65.3; night |
| fog_spring | -38.0 wind; boards -9.7; town -46.8; rain | -35.2 wind; boards -12.5; town -41.2; rain | -39.5 surf; boards -8.2; town -45.8; rain | -42.9 wind; boards -4.9; town -57.9; night |
| clear_winter | -52.1 surf; snow +9.9; town -39.9; dawn | -50.2 surf; snow +8.1; town -39.5; day | -48.8 surf; snow +6.6; town -41.4; snow | -50.8 surf; snow squeak +12.4; town -65.4; snow |
| snow_winter | -39.4 wind; snow -7.8; town -39.6; snow | -33.8 wind; snow -13.7; town -40.4; snow | -37.1 wind; snow -10.4; town -39.8; snow | -37.8 wind; snow -9.8; town -65.3; snow |

**brook_mouth** (bed dBFS and its loudest layer; the steps' ground and how far over the bed; crickets, crowd, the town's murmur dBFS; the music's mood)

| day | 9 h | 13 h | 20 h | 0:30 |
|---|---|---|---|---|
| clear_summer | -40.3 surf; sand -8.5; town -46.6; sea | -40.4 wind; sand -8.3; town -41.9; day | -57.3 surf; sand +8.5; town -46.6; dusk | -48.2 cric; sand -0.5; crickets 1.00, town -59.4; night |
| storm_summer | -34.6 wind; wet sand -12.4; town -46.5; day | -31.3 wind; wet sand -15.7; town -43.7; storm | -35.9 surf; wet sand -11.2; town -46.6; dusk | -38.7 wind; wet sand -8.3; crickets 0.95, town -56.1; night |
| rain_autumn | -36.2 wind; wet sand -10.8; town -43.1; rain | -32.7 wind; wet sand -14.3; town -41.0; rain | -34.1 wind; wet sand -12.9; town -45.9; night | -36.4 wind; wet sand -10.7; town -66.2; night |
| fog_spring | -33.4 surf; wet sand -13.6; town -49.0; rain | -32.8 wind; wet sand -14.3; town -43.7; rain | -35.1 surf; wet sand -12.0; town -49.0; rain | -40.0 wind; wet sand -7.0; town -61.6; night |
| clear_winter | -48.7 surf; snow +6.6; town -42.5; dawn | -47.0 surf; snow +4.9; town -41.5; day | -44.8 surf; snow +2.6; town -45.3; snow | -47.7 surf; snow squeak +9.4; town -66.5; snow |
| snow_winter | -36.6 wind; snow -10.5; town -40.8; snow | -31.0 wind; snow -16.6; town -43.9; snow | -34.2 wind; snow -12.8; town -42.6; snow | -35.0 wind; snow -12.1; town -67.8; snow |

**belvedere** (bed dBFS and its loudest layer; the steps' ground and how far over the bed; crickets, crowd, the town's murmur dBFS; the music's mood)

| day | 9 h | 13 h | 20 h | 0:30 |
|---|---|---|---|---|
| clear_summer | -43.3 surf; grass -4.2; town -45.2; day | -38.6 wind; grass -9.0; town -39.9; day | -54.4 leav; grass +6.9; town -44.4; dusk | -47.3 cric; grass -0.2; crickets 1.00, town -56.5; night |
| storm_summer | -33.8 wind; wet grass -11.4; town -43.3; day | -30.1 wind; wet grass -15.2; town -42.9; storm | -37.2 wind; wet grass -8.0; town -44.3; dusk | -37.0 wind; wet grass -8.2; crickets 0.95, town -55.3; night |
| rain_autumn | -34.9 wind; wet grass -10.4; town -40.5; rain | -31.1 wind; wet grass -14.2; town -39.7; rain | -33.4 wind; wet grass -11.8; town -42.8; night | -34.8 wind; wet grass -10.4; town -65.4; night |
| fog_spring | -35.0 wind; wet grass -10.2; town -47.6; rain | -31.4 wind; wet grass -13.8; town -41.5; rain | -36.6 wind; wet grass -8.6; town -46.6; rain | -39.1 wind; wet grass -6.1; town -58.5; night |
| clear_winter | -49.1 surf; snow +7.0; town -40.3; dawn | -46.7 wind; snow +4.6; town -39.8; day | -46.1 surf; snow +3.9; town -42.1; snow | -47.2 wind; snow squeak +8.9; town -65.5; snow |
| snow_winter | -35.9 wind; snow -11.4; town -39.7; snow | -30.4 wind; snow -17.1; town -41.0; snow | -33.6 wind; snow -13.5; town -40.2; snow | -34.3 wind; snow -12.8; town -65.7; snow |

**forest_edge** (bed dBFS and its loudest layer; the steps' ground and how far over the bed; crickets, crowd, the town's murmur dBFS; the music's mood)

| day | 9 h | 13 h | 20 h | 0:30 |
|---|---|---|---|---|
| clear_summer | -46.2 leav; litter -0.4; town -41.9; day | -40.9 leav; litter -5.7; town -41.7; day | -54.2 leav; litter +7.6; town -41.7; dusk | -51.7 leav; litter +5.1; crickets 0.15, town -57.3; night |
| storm_summer | -36.8 leav; wet litter -12.7; town -43.2; day | -32.6 leav; wet litter -17.2; town -44.9; storm | -40.3 leav; wet litter -9.2; town -41.7; dusk | -40.1 leav; wet litter -9.4; crickets 0.14, town -57.3; night |
| rain_autumn | -37.7 leav; wet litter -8.9; town -41.7; rain | -34.4 leav; wet litter -12.1; town -41.7; rain | -36.7 leav; wet litter -14.1; town -41.7; night | -37.9 leav; wet litter -13.0; town -67.4; night |
| fog_spring | -38.3 leav; wet litter -11.2; town -44.4; rain | -34.8 leav; wet litter -14.7; town -43.2; rain | -39.6 leav; wet litter -9.9; town -44.1; rain | -41.6 leav; wet litter -7.9; town -59.2; night |
| clear_winter | -51.2 leav; snow +9.0; town -42.0; dawn | -48.9 leav; snow +6.8; town -41.7; day | -48.9 leav; snow +6.8; town -41.8; snow | -49.3 leav; snow squeak +11.0; town -67.5; snow |
| snow_winter | -40.0 leav; snow -7.2; town -41.7; snow | -35.1 leav; snow -12.0; town -41.7; snow | -38.1 leav; snow -9.4; town -41.7; snow | -38.7 leav; snow -8.9; town -67.4; snow |

**forest_deep** (bed dBFS and its loudest layer; the steps' ground and how far over the bed; crickets, crowd, the town's murmur dBFS; the music's mood)

| day | 9 h | 13 h | 20 h | 0:30 |
|---|---|---|---|---|
| clear_summer | -53.0 leav; litter +6.4; town -45.5; day | -47.7 leav; litter +1.0; town -45.5; day | -62.8 leav; litter +16.1; town -45.5; dusk | -55.5 cric; litter +8.9; crickets 0.15, town -61.2; night |
| storm_summer | -43.4 leav; wet litter -6.1; town -47.0; day | -35.1 rain; wet litter -14.7; town -48.8; storm | -46.7 leav; wet litter -2.8; town -45.5; dusk | -46.5 leav; wet litter -3.0; crickets 0.14, town -61.2; night |
| rain_autumn | -42.9 leav; wet litter -3.7; town -45.6; rain | -40.7 leav; wet litter -5.9; town -45.5; rain | -43.2 leav; wet litter -7.7; town -45.5; night | -44.6 leav; wet litter -6.2; town -71.3; night |
| fog_spring | -43.7 leav; wet litter -5.8; town -47.9; rain | -40.7 leav; wet litter -8.8; town -47.1; rain | -44.8 leav; wet litter -4.7; town -47.9; rain | -48.1 leav; wet litter -1.4; town -63.0; night |
| clear_winter | -55.9 leav; snow +13.8; town -45.8; dawn | -54.2 leav; snow +12.1; town -45.5; day | -53.9 leav; snow +11.7; town -45.7; snow | -54.5 leav; snow squeak +16.2; town -71.4; snow |
| snow_winter | -45.9 leav; snow -1.3; town -45.6; snow | -41.3 leav; snow -5.8; town -45.5; snow | -44.2 leav; snow -3.2; town -45.5; snow | -44.8 leav; snow -2.8; town -71.3; snow |

### What to hear in the engine (round 4, outdoors)

- Steps: `Dev.Tp promenade.sunset` (slabs: a click and grit), walk onto the beach east of it (`Dev.Tp tq3.beach_castle`:
  dry sand's hiss; down to the water: wet sand), `Dev.Tp wind_pier_head` (the concrete deck), `Dev.Tp brook_bridge` and
  `Dev.Tp bird_hide` -> the boardwalk (planks, now and then a creak), `Dev.Tp yard.s-park-lawn` (the park's gravel
  paths, grass beside), `Dev.Tp cliff_lookout` -> the upland wood (needles; in October dry leaves crackle). With
  `lyud.Weather.Preset rain`: wet slabs slick, puddles; `snow`: snow everywhere wins.
- Crickets: July, `Dev.Do time.night`, `lyud.Weather.Preset clear`, `Dev.Tp aton_belvedere`: a meadow chorus; walk into
  the upland's pines: it thins to a few far ones.
- The pier's music: `Dev.Tp wind_pier_head`, `lyud.Music.Next` by day: a "sea" cue (`lyud.Sound.Debug 1` shows the mood).
- The promenade's evening: a dry July evening (`Dev.Do time.evening` or 19:30, `lyud.Weather.Preset clear`),
  `Dev.Tp promenade.evening`: people strolling beside you as you walk along; on the beach below, a murmur up the wall;
  `lyud.Street.Force prom_evening 0`: it fades in 4 s.
- The market: a Saturday 10:00, `Dev.Tp town_road.market` outside the shell: its buyers; a Tuesday: half; 15:00: gone.
- The brook: `Dev.Tp brook_bridge` (the water under the planks), walk 40 m off: gone; January at -10 C: hardly a sound.
