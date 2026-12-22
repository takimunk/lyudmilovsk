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
