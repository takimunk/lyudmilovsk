# Sound by place, 2026-12-22 (branch `sound-places-a-1222`)

Each place walked through in the code, hour by hour and in each kind of weather: what plays there, how loud, how it
starts and stops at the door, how often its loops come round, what the steps sound on, what the music does. Then the
worst things found, fixed with the sounds already in the repo (no new wavs, no generation). The outdoor places (the
Aton coast, the promenade, the market, the forest, the pier) are in the second part of this audit (another branch).

How it was measured (nothing heard in the engine: the cloud cannot build or run Unreal):

- The takes' loudness from `python3 tools/audio_levels.py --takes` (BS.1770-style LUFS of the committed wavs), times the
  code's gains = the level at the ear with the sliders at 1 (a placed one-shot at 1.5 m, its full level).
- The bed (wind, surf, rain, snow, crickets through the walls, the rain on a place's glass, a cabin's thin roof) from
  `tools/audiosim/run.sh places` (new, `tools/audiosim/places.cpp`): AmbienceDSP rendered with the walls on (Enclosure 1),
  the place's windows, its distance to the sea, in six weathers; and the player's steps on each place's floor.
- The rules of the places (the club's people, the cable car's grip over the supports, a hall's announcements, a loop's
  wander) are plain C++ in `Private/Audio/SoundscapePlaces.h`, checked by `run.sh test` (PlacesTest) like the day's rules.
- The music: cues are RMS -21 dBFS (their sidecars) x MusicVolume 0.45, about -28 dBFS at the ear; any room (Outdoors
  under 0.4 without the open sky round) asks for the `club` mood (3 cues of ~120 s) after 3 s.

The bed inside each place (dBFS RMS; `run.sh places`):

| place | calm | summer night | windy 9 m/s | rain 3 mm/h | heavy rain 10 | snow | steps (was -> now) |
|---|---|---|---|---|---|---|---|
| club hall | -63.4 | -64.4 | -47.3 | -53.8 | -46.8 | -59.5 | -46.7 linoleum (as was) |
| hero's room | -63.4 | -64.4 | -47.3 | -53.8 | -46.8 | -59.5 | -46.7 linoleum |
| cabin (riding) | -68.0 | -72.7 | -47.9 | -47.4 (roof, glass) | -41.5 | -59.8 | -46.7 lino -> -45.8 terrazzo |
| station hall | -68.6 | -75.1 | -47.9 | -51.9 | -45.8 | -62.2 | -46.7 lino -> -45.8 terrazzo |
| flat | -68.7 | -75.4 | -47.9 | -51.1 | -45.3 | -61.9 | -46.7 linoleum |
| diner | -68.6 | -75.1 | -47.9 | -50.7 | -45.1 | -61.6 | -46.7 lino -> -45.8 tiles |

## Indoors

Levels: LUFS at the ear (sliders 1). "Was" is the code before this branch, "now" after it. Morning = 7-10, noon = 12-15,
evening = 18-22, night = 0-6. Summer and winter differ indoors only through the bed (snow, the dark hours of the music's
`snow` mood outdoors); a room's mood is `club` all year.

### The club hall (Lvl_Scene01, where the game starts)

Layers: the room tone (`club_room_tone`, 19.5 s loop, -29.6 LUFS; was x0.5 = -35.6, now x0.38 = -38.0, 2D, faded over
2 s by the nearest person within 60/15 m); each placed person a burst of `keyboard_typing` (4 takes, -31.4), `mouse_clicks`
(2, -38.5) or `console_game_far` (3, -35.2) at their desk (room attenuation, gone by 16 m; was x0.5, now x0.6 x0.8..1.1);
a vending machine's hum within 10 m (`vending_hum` x0.3 = -35.8, was silent); the bed through the walls; the music,
`club` mood (~-28 dBFS). Steps: linoleum (the default), its 0.6 s ring.

| time | calm (summer) | rain | snow (winter) | music |
|---|---|---|---|---|
| morning | nobody at the desks before 10 (the clerk from 10 on weekdays): the room tone alone, -38 | + rain through the walls -54 | + -60 | `club` cue, a silence of 50-160 s between |
| noon | the clerk, the owner, the streamer: typing at -36 near, -45 three desks off; the room under it | rain -54 under everything | snow -60 | `club` |
| evening | most of the 11 regulars: bursts all round the room | the same, rain -54 | the same | `club` |
| night | the owner till 2, then nobody: the room tone alone, -38 | rain -54 | -60 | `club` (no night mood indoors) |

Was: every person had **one take for the whole game** (`Pick` once at the start), started with a 0.15 chance each half
second after it ended: the same 5 s of typing again and again with 0.5-6 s gaps, at one level (the typist sim: 244 of
245 bursts the same take as the last, no stop longer than 14 s in half an hour). The room tone started at the loop's
first second every time and stood 2 dB **over** a person typing at the next desk (no foreground). Now: a new take every
burst, never the same twice, 0.8..1.1 of the level, a breath of 0.6-4.5 s or one time in six a stop of 14-38 s (0
repeats, 35 longer stops in 30 min, never a minute of silence); the room tone 2 dB under the people, from a random point
of its loop, wandering 0.85..1.08 every 6-14 s. Doors: the tone fades 2 s in and out by the people's distance.

### The hero's room (P-HOME, off the club hall)

No town room tone of its own (P-HOME is not in `plot_tones`), so the club's room and people were heard **at full**
through the doorway's wall, and the steps and the ring were the default's. Now the room says its place (`SetPlace`:
linoleum by the rug, a dry small room's 0.4 s ring, Hush 1): the club's tone -46 and the people -45 behind the wall.
Sleeping there at night: the fans at -46, the bed through the earth -63; the record player holds the music
(`SetMusicHold`, as before).

| time | calm | rain | snow | music |
|---|---|---|---|---|
| morning, night | the club's fans behind the wall -46, nothing else | + rain -54 | + -60 | `club` |
| noon, evening | + keyboards behind the wall -45..-52 | | | `club`, or held by his record |

### The cable car: a cabin and the ride

Layers: the drive (`cabin_motor`, 11.5 s loop, -25.6 x0.6 = -30.0, fades in 1.2 s at the departure, out 1.5 s at the
arrival, pitch with the speed); the doors (`cabin_door` x0.7-0.8, -30..-31) and the station's chime at arrival; the
announcer (`line.transport.next_/arrive_/view_`, trimmed to -16, x0.9) on the departure, the view and the arrival;
someone's word every 30-60 s; the bed through the glass, the rain drumming on the roof (open sky). A ride between two
stations is 80-130 s, the whole sea line ~13 min: the drive's loop comes round 7-70 times.

| time | calm | rain | snow | music |
|---|---|---|---|---|
| morning (5:45 on), noon, evening | drive -30, bed -68 | drive -30, rain on roof and glass -47 (-42 heavy) | drive -30, bed -60 | the outdoor mood goes on (open sky 0.75+) |
| night | no service (cabins in the depot) | | | |

Was: the cabin's support passes (`cabin_sheave`, 3 committed takes) were **never played**; the drive was one 12 s
loop at one level for minutes; the steps were linoleum and the ring a 0.6 s room in a 2 m glass egg. Now: the grip
clacks over each support train it passes (pylons, a station's ends; convergence sheaves within 15 m one clack), every
10-30 s at 6 m/s (-28, x0.7 aboard, x0.55 for a cabin passing near); the drive wanders 0.85..1.05 every 5-11 s (never in
its spin-up); aboard: terrazzo steps, a small hard box's ring (0.28 s), the rain ticking on the glass all round.

### A cable car station: the hall, the platform, the announcements

Layers: the hall's loop (`station_hall`, 19.5 s, -30.2 x0.5 = -36.2, played within 90 m); the chime (`station_chime`
-19.5 x0.5-0.6) and the announcer (x0.8-0.85, ~-17) every 2.5 min while the player is in the hall, and when a cabin comes
within 90 m; the lift's hum and doors; the vending machine (`vending_hum` x0.3 within 10 m, its drop when buying: was
silent). A wait for a cabin: 1-3 min (the hall's loop round 3-9 times).

| time | calm | rain | snow | music |
|---|---|---|---|---|
| morning (5:45-6:45) | hall -36, announcements every 4 min now (2.5 before) | + rain on the hall's glass -52 | -62 | the outdoor cue goes on (a passage now) |
| noon, evening | hall -36, announcements every 2.5 min, a cabin's chime | rain -52 | -62 | the same |
| 23:15-0:15 | every 4 min now | | | |
| night (0:15-5:45, shut) | was: "welcome, take the lift" every 2.5 min in a locked hall; now nothing, the loop at 0.3 (-46.6) | | | |

Was: the chime and the voice started **at the same instant** (the 2.5 s chime under the first words); a shut hall went
on announcing all night; each time the hall was reached its loop began at its first second (`Play()`); the end stations'
turn wheel (`station_wheel`, committed) was never played; walking through the hall to the platform the outdoor cue was
cut after 3 s and a `club` cue started, to be cut again on the platform. Now: the words 1.8 s after the chime (one
announcement at a time); nothing said while shut, the loop at 0.3; every 4 min in the first and last hour; the loop
faded in from a random point; the wheel's drone within 45 m while the line runs (x0.45 = -31.1, a 3 s spin-up); the
hall and the platform keep the music as it was outside (`SetPassage`); terrazzo underfoot, the hall's 1.1 s ring, windows
0.4.

### A flat (the town's blocks: the `residential` plots, 15 of them)

Layers: the `flat_radio` tone: a neighbour's radio through the wall (`radio_wall`, standing in `rest_music`, a 64 s
restaurant tune, -25.5 x0.1 = -45.5), windows 0.5, linoleum.

| time | calm | rain | snow | music |
|---|---|---|---|---|
| morning (7-), noon, evening | the radio through the wall -45.5 | + rain on the windows -51 | -62 | `club` cue over it |
| night (23-7) | was: the same radio all night; now `flat_night`: a fridge's hum somewhere, -51.3 | rain -51 | -62 | `club` |

### The diner «Чайка» (by the Academgorodok station)

Was: **no sound at all** of its own. Its three sounds were looked up as `S_diner_plate_01`, `S_clink_01`,
`S_diner_pour_01`, never made: serving a dish, the mug under the urn's tap and the coffee's pour were silent. The steps
were linoleum on its checkered tiles. Now:

| time | open (a waitress on shift) | rain | snow | music |
|---|---|---|---|---|
| morning, noon, evening | the murmur (`rest_room` x0.3 = -36.5, wandering 0.85..1.1), the grill (`rest_sizzle` x0.25 = -36.2), the pie case's compressor (`vending_hum` x0.2 = -39.3); cups, plates, a glass, the till behind the counter every 6-16 s (-28.6); the plate set down -24.4, the clink and the pour at the urn | + rain on the long windows -51 | -62 | `club` |
| night (shut, locked) | only the pie case's hum near the car | | | |

From the street within 30 m the car's loops are heard at 0.4 (close attenuation, gone by 16 m); the loops fade in over
2.5 s as the car is reached and out over 3 s; in and out of the door they move over 1.5 s. Tiles underfoot, a
linoleum-like 0.6 s ring (booths and upholstery), windows 0.6.

## Findings, worst first

1. **The diner was silent** (above). **Fixed**: its room (murmur, grill, compressor, cups) and the plate, clink and pour
   through `diner_plate` / `diner_clink` / `diner_pour` -> the restaurant's takes (`sound_alias.json`).
2. **The club's people looped one take each** for the whole game, at one level, with a coin toss between. **Fixed**
   (above; `SoundscapePlaces.h` ClubPause, audiosim: 0 repeats, a stop every ~50 s).
3. **The station's chime under the announcer's first words; a shut hall announcing all night.** **Fixed.**
4. **The ride: the support passes never heard, one 12 s drive loop for minutes.** **Fixed** (sheaves, wander).
5. **Music through a station**: the cue cut at the hall and a `club` cue started, cut again on the platform. **Fixed**
   (`SetPassage`). **A cue could start under an announcement or a talk**: now it waits for the words to end (any place).
6. **No foreground in the club**: the room tone over the typing. **Fixed** (0.38 / 0.6).
7. **The hero's room heard the club at full through the wall.** **Fixed** (Hush).
8. **Flats played the neighbour's radio all night.** **Fixed** (a room tone's `night`, `flat_night`).
9. **Wrong floors**: the cabin, the stations and the diner were linoleum with a 0.6 s room. **Fixed** (terrazzo/tiles,
   the cabin a small hard box, `SetPlace`).
10. **Never played, committed**: `cabin_sheave`, `station_wheel`, `vending_hum` (outside the cold counters),
    `vending_drop`. **Fixed** (all four play now).
11. **Loops started at their first second at every door**: the club's room tone, the station halls'. **Fixed** (random
    start). Checked and fine: the club's tone, the halls' and the diner's loops all fade (2 / 1.5 / 2.5 s), none cut.

Open: the club's floor is not known in the data (the level's meshes; linoleum kept); the owner in his booth types like
the regulars (the sound goes by the placed body's index, not what the person does); the music has no mood of its own for
a flat, the diner or the station (all `club` indoors, the station now keeps the outdoor one); the bed through a basement's
walls (the club) is as through any wall (rain at -54); the radio through a flat's wall is a restaurant tune
(`radio_wall` waits for its import); the far one-shots are not muffled indoors (the outdoor branch's); a cue's moods are
from its file name only.

## Listen on the Mac

- **The club** (`Dev.Tp club_wake`, or a new game): `Dev.Do time.evening`: typing and clicks all round, each burst
  different, sometimes a desk goes quiet for half a minute; the fans under them. `Dev.Do time.night` then 3:00
  (`Dev.Do time.plus_day` as needed): the fans alone. `lyud.Sound.Debug 1`: `indoors: floor 3 space 3 place -`.
- **The hero's room** (`Dev.Tp city.p_home`): the club's fans and keyboards behind the wall, much lower than in the hall;
  walk out through the doorway: they come up over 1.5 s.
- **A ride** (`Dev.Do transport.aton`, call a cabin, ride to Academ), `Dev.Do time.noon`: a clack-clack and a creak over
  each pylon (every 10-30 s), the drive breathing a little; `lyud.Weather.Preset rain`: drumming on the roof and ticks on
  the glass; walk in the cabin: hard terrazzo clicks, hardly any ring.
- **A station hall** (`Dev.Do transport.zenit`) at noon: the chime, then the words after it; wait 2.5 min. At 3:00
  (`lyud.Birds.Time 3` or the dev clock): no announcement, the hall quieter. On an end station's platform
  (`Dev.Do transport.polar`, walk to the wheel): its slow drone. Walk from the street through the hall to a cabin while a
  cue plays: it goes on.
- **A flat** (`Dev.Tp city.q.home_holm.1`) at `Dev.Do time.noon`: the neighbour's radio, faint; `Dev.Do time.night`:
  only a low fridge hum.
- **The diner** (`Dev.Do transport.academ`, out of the station's street door and across, ~30 m; `Dev.Do food.diner_open`
  if nobody is on shift): from the steps the murmur and the grill faintly, inside fully; cups and plates behind the
  counter; buy a dish (a plate set down), pour a coffee at the urn (the clink, the pour). `lyud.Weather.Preset rain`: rain
  on the long windows. At night (shut): only the pie case's hum.
- **Any vending machine** (the club's, a station's): a hum within 10 m, the drop when buying.
- Compile risks (written blind): `UAudioComponent::FadeIn(Duration, Level, StartTime)`, `AdjustVolume`, `GetPlayState()`
  (as in round 3); `TArray<TArray<float>>` in a UCLASS without UPROPERTY; `std::pair<float, float>` over
  `FLine::Spans` in `LyudTransport.cpp`; `CablewaySim.h` / `StationLife.h` newly included in `LyudStationFurnish.cpp`;
  `UE_ARRAY_COUNT` cast to int32 for `FMath::RandRange`.

## Outdoors (branch `sound-places-b-1222`): the coast, the promenade, the market, the wood and the pier by place

How it was walked: in code (`ULyudSoundscapeSubsystem`, `AmbienceDSP`/`AmbienceWeather`, `SoundscapeDay.h`, the brook's
`ALyudNorthRiver`, the far one-shots, the music's moods) and through `tools/audiosim/run.sh outdoor` (new; `day.cpp`):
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

### The places through the day (`tools/audiosim/run.sh outdoor`, after the fixes)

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
