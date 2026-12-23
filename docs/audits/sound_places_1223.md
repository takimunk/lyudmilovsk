# Sound of places, 2026-12-23 (branch `night-snd-1222`)

The map walked by ear, place by place, by day, at night, in the rain and in the snow, looking for four things: places
that are **silent** (nothing of their own over the weather), that **loop** audibly (one short bed with nothing over it),
that **cut off** (a hard edge between two zones), and that **sound alike** (two different places, one signature). Each
was given a quiet character of its own from the sounds the repo already has: no generation, no new or rewritten wav,
`tools/town_sounds.py`'s ids untouched. Nothing was heard in the engine (the cloud cannot build or run Unreal); what
to listen for on the Mac is at the end of each part.

The rounds before: docs/audits/sound_places_1222.md (the club, the hero's room, the cable car and stations, the flats,
the diner; the coast, the promenade, the market, the wood, the pier), docs/audits/sound_polish_1222.md (the mix, the
town through a day), docs/audits/silent_sounds_1222.md (ids with no sound). What they fixed is not repeated here.

## How it was measured

- **`tools/audiosim/run.sh map`** (new, `tools/audiosim/map_ear.py`): every room on the map that has things in it (86),
  from the data the game reads: its room tone (Content/City/interiors.json) by day, at night, in the rain and shut, the
  stand-ins (Content/City/sound_alias.json), the committed takes (length, loop or not, LUFS of `audio/sfx`) and the
  trims (sound_gain.json); every `AttachLoop` in the C++ and whether it starts at a random point of its take. It
  reports SILENT, LOOP (one loop under 30 s, nothing over it), ALIKE (one signature, the same loop and the same
  one-shots, at kinds of place that are not the same kind), STEP (a loop many things share, all from the take's first
  second at pitch 1). `--rev HEAD` measures the committed state: the "was" columns below.
- **`tools/audiosim/run.sh outdoor`** (round 4's, extended): six more places of `Content/UI/map.json` (Akademgorodok,
  the Sun Square, the cliff's lookout, the Mayak lighthouse, the old orchard, the spring's ravine) at 9, 13, 20 and
  0:30 h through six of the weather engine's days; the "was" built from HEAD's rules with the same places.
- **`tools/audiosim/run.sh north`** (new, `places.cpp`): the North's fifteen places (Content/North/north.json), the
  fumaroles each has within the 70 m they are heard in, the cone's grumble (rate, its peak over a calm bed) and how
  many of the valley's same-take loops stay in step.
- **`tools/audiosim/run.sh test`** checks the new rules (LoopStart, LoopPitch, VolcanoRumble/Gain, CampusHush, the
  murmur's reach); built with `-Wshadow -Woverloaded-virtual -Wunreachable-code-loop-increment -Werror`: all pass.
  `tools/citysim/run.sh`: 937 passed. The four checks (unity names, console names, editor-only, packaging): 0 problems.

## The numbers, before -> after

| what | was (HEAD) | now |
|---|---|---|
| rooms with things and no tone at all (SILENT) | 20 (the bridge house, the Far Light, kiosks 1/3/4/5, both lifeguard towers, the boathouse, the sea wall's ten flats, the fair's canopy) | 1 (the fair's canopy: outdoors, the fair's own loops) |
| room-tones that are one short loop alone (LOOP) | 25 (the six halls on one 19.5 s hush, the repairers' 2 s tick, the flats' 9.5 s fridge all night) | 0 |
| kinds of place sharing a signature with another kind (ALIKE) | 28 kinds in 9 signatures; the school, the clinic, the sanatorium, two clubs and the community hall all `station_hall` alone; the market hall, the barber's, the photo studio, the souvenir shop, the rental and two blocks' shops all `station_hall` + coins | 20 kinds in 9, each of the same function (two workers' clubs, the cafes and the commune canteens, the bakery and the pasty bar, the beer and the dumpling bars, the fish shop and the ice-cream kiosk, the library and the book stall, the repairer's kiosk and the repair shops) |
| beds (loops) shared most | `station_hall` under 18 kinds of place | `station_hall` under 13 (the big rooms' hush, each with one-shots of its own over it), 11 different beds in all (was 7) |
| room tones started at their loop's first second | every one, every door | from a random point, wandering 0.88..1.06 |
| loops many things share, started in step | 18 of 18 `AttachLoop` calls from the take's top at pitch 1 (the valley's 25 vents and steams on one 4 s take; 24 pairs in step at the Fumarole Valley's middle, 16 at the crater) | the shared ones vary (start and pitch): 0 pairs in step; 14 single things keep their first second (a projector, a heartbeat, Europa's breath) |
| the town's murmur at 13 h on a clear summer day | -39.5 dBFS at the market, **and** -39.5 in Akademgorodok, at the Aton coast's brook bridge (-39.5), on the boardwalk (-39.6), the belvedere (-39.9), in the old orchard (-39.5) and the spring's ravine (-39.9): the woods behind the coast were the market square | the market and the Sun Square -39.5/-39.6 (in the streets); Akademgorodok -45.5; brook bridge -42.9, boardwalk -45.5, belvedere -45.9, orchard -45.2, ravine -45.9, the forest's edge -47.7, the lookout -51.9, the Mayak -57.7 |
| place-hours where the town's murmur is louder than the whole bed (of 24 a place) | academ 11, ravine 15, orchard 8, forest_deep 8, brook bridge 7, boardwalk 6 | academ 6, ravine 7, orchard 5, forest_deep 5, brook bridge 6, boardwalk 4 (the market 14 and the square 9 kept: they are the town) |
| the North away from its loops | wind, needles, the river near it, nothing else: the meadows, the rim, the saddle, the snowfield, the lava field silent but for the weather | the steaming cone grumbles: 12-15 an hour at its foot (-34..-35 dBFS peaks over a -51 bed, 5 s each), 8-12 at the rim, the snowfield and the lava, ~2 at the camp and the old cone, ~1 at the meadows' edge, none at the gate, the hut, the beach |

## Fixes, most audible first

1. **Twenty rooms were silent and six public buildings were one hall.** Seventeen new room tones and seven changed,
   all from takes that exist (`tools/city/content/talk.json` "tones", "tone_by"; interiors.py writes them; 37 tones on 85
   plots, was 18 on 66). A tone can be one-shots with no loop (a kiosk). The new beds: `lift_hum` (the clinic's strip
   lights and lift, the bridge house's lifts), `cat_purr` (the pier lighthouse's cat), `radio_static` (the keeper's
   receiver in the storm, a lifeguard tower's set), `ship_creak` (the boathouse's timbers), the clock (`clock_tick` ->
   `sail_stopwatch`: a public building after hours, the Far Light's lamp clockwork, a sea-wall flat's kitchen clock);
   one-shots that were in the repo and unused by any room: `chalk`, `pencil_scratch`, `phone_dial`, `pingpong_ball`,
   `scissors`, `sewing_rattle`, `music_box`, `lighter_flick`, `pack_open`, `kettle_whistle`, `radio_tune`, `lift_ding`.
2. **Every loop a field of things shares started in step.** `AttachLoop(..., Vary)`: a random point of the take and a
   pitch of 1 +- Vary (`Places::LoopStart`, `LoopPitch`). The Fumarole Valley's vents (7%, a bigger vent a little lower),
   steams (8%, on the 0.75 they had), mud pots (9%), the spring (5%), also faded in over 1.5 s (they came in at full);
   the vending machines (5%), the stations' halls (3%), the cabins' drives (start only: the speed sets the pitch), the
   lifts (3%), the diner (3%), the restaurant's kitchen (3%), the fair's stalls (3%), the yacht school's halyards (2%),
   the camp's fire (4%).
3. **A room tone started at its first second at every door and stood still for minutes.** `ULyudCityThings::SetTone`
   fades a new loop in from a random point; `TickTone` wanders its level 0.88..1.06 every 7-16 s, glided over 4 s (not
   inside the fade-in). Shop after shop on the promenade's row no longer replays the same seconds of the hush.
4. **The woods, the coast and Akademgorodok had the market square's murmur.** `Day::TownMurmur`: all of it in the
   town's streets (within 350 m of the centre), half by 750 m, gone past 1.8 km as before; Akademgorodok's lanes half
   (`Day::CampusHush`, -6 dB within 70 m of map (-240, 625), the town's own by 160 m). The steps and the leaves now lead
   in the orchard, the ravine and the lanes.
5. **The North was silent between its loops.** The steaming cone grumbles (`Places::VolcanoRumble`, `VolcanoGain`;
   `UpdateFar` -> `ULyudAmbienceSynth::Strike(Dist + 3 km, Pan, Gain)`: the thunder voice took a gain, 1 for the
   storm's): a low roll under 300 Hz, never the crack (that is under 1.5 km), 17 dB under a storm's thunder 3 km off,
   none in a gale, a little more often at night. One Poisson clock in the 1 Hz update, no allocation.
6. **The flats at night were a 9.5 s fridge alone for eight hours.** `flat_night`: now and then the house settling, a
   tap upstairs (every 1-3 min, at 0.15).

Cut-offs: none found that were not already faded. The room tones cross-fade (out 1 s, in 1.5 s; two components at most),
the station keeps the music (`SetPassage`), the crowds fade 4 s, the loops of things fade 1.5-3 s; a kiosk's tone (no
loop) after a shop's lets the shop's loop fade out in 1 s.

## By place and condition

"Was" is HEAD. Levels are LUFS at the ear with the sliders at 1 (a tone's loop x its volume; the one-shots 2-5 m off at
their `shot_volume`). Day 7-22, night 22/23-7, rain = the tone's `weather.rain`, shut = the plot's hours over (the
tone's `closed`). The outdoor beds are dBFS RMS (`run.sh outdoor`), not LUFS.

### The club (Aton hall), the hero's room, the stations, the cabins, the diner, the flats by day

As round 1222 left them (docs/audits/sound_places_1222.md "Indoors"); this round: the club's vending machine and the
stations' machines from their own point of their hum and pitch; each station's hall loop from its own point (was the
same second at seven stations); each cabin's drive from its own point; the lifts' hum varied; the diner's three loops
from their own points.
Listen: two vending machines side by side (a station hall) no longer comb into one; a station's hall at its door
starts mid-hush.

### The coast: the south trail, the Aton coast, the beach terraces, the pier, the lighthouses

| place | day | night | rain | snow | was -> now |
|---|---|---|---|---|---|
| brook bridge, boardwalk, belvedere (`run.sh outdoor`) | leaves -39..-43, the murmur under them | crickets in summer | rain and leaves | the snow's hush, steps on it | the murmur -39.5 -> -42.9 / -45.5 / -45.9 at 13 h: the coast is no longer the market |
| the cliff's lookout | surf -42.7, wind -38.9 at noon | crickets -48 | wind | -46..-48, steps +4..+8 over it | the murmur -45.9 -> -51.9 |
| the Mayak lighthouse (outside) | surf, wind | crickets | the fog signal (bed) | wind | the murmur -51.6 -> -57.7 (the town is a long way off; the sea and the lamp's signal lead) |
| the town's beach, the promenade | as round 4 | | | | the murmur -0.8..-1.4 dB (past the town's 350 m) |
| the pier's head | surf | | | | the murmur -46.4 -> -50.8 (out over the water) |
| the pier lighthouse's room (P-PIER) | the cat purring -51.8 (was the station's hush -52.2), the buoy, a foghorn, a ship, the boards every 16-45 s | the same | the receiver hissing -50.3 (was the hush) under the dial, morse and pips every 5-14 s | as day | its own bed instead of the station's |
| the Far Light (P-FARLIGHT, the keeper's rock) | the lamp's clockwork -55, the buoy, a foghorn, the boards, the pips every 18-50 s | the same | the same, rain on every pane (windows 1) | | was silent |
| the lifeguard towers (P-LIFEGUARD1/2) | the set hissing -55, the whistle, the water log's pages, a radio tune every 20-60 s | the same | rain on the glass all round | | was silent |
| the boathouse (S-SAIL-SCHOOL) | the timbers creaking -49, a block, a rope, a buckle, a halyard every 10-30 s | | | | was silent |

Listen: `Dev.Tp brook_bridge` at `Dev.Do time.noon`: the leaves and your steps on the planks lead, the town is a far
murmur under them (was as loud as on the market). `Dev.Tp city.p_pier` (go up to the keeper's room): a soft purr
somewhere, now and then the buoy; `lyud.Weather.Preset rain`: the receiver's hiss and the dial. `Dev.Tp
city.p_farlight`: a slow tick; `city.p_lifeguard1`: a faint hiss, a whistle now and then; `city.s_sail_school`: wood
creaking, blocks clicking.

### The town: the promenade, the squares, the streets, the market, the kiosks, the shops

| place | day | night | rain | shut | was -> now |
|---|---|---|---|---|---|
| the Sun Square, the market's outside | the murmur -39.5 leads | crickets | rain | | unchanged (the town's middle) |
| the market hall (P-MARKET) | voices along the stalls -42.0, change, paper, the scales every 5-14 s | | rain on the shell's glass (0.6) | the shut cafe's hush | was the station's hush -48.6 + coins, as a barber's |
| the barber's (W1 units) | the hush -50.2, scissors (3 in 5), the hot towel's steam, the till every 6-18 s | | | silence (locked) | was a shop: hush + coins |
| the souvenir shop | the hush, a music box now and then, the till, paper, the door's bell every 16-45 s | | | | was a shop |
| the photo studio | the hush, the shutter and its slide, prints, the till every 14-40 s | | | | was a shop |
| a shop (rentals, the Wave house's and T4-2's ground floors) | the hush -48.6, coins, paper, the door's bell every 14-40 s | | | | was coins alone |
| the repairers (W1 workshops, kiosk 6) | the wall clock -52.9, the stitching machine, a drawer of parts, the till every 20-55 s | | | | was the 2 s tick alone, all day |
| the newspaper kiosk (P-KIOSK1) | papers, change, the payphone dialled every 14-40 s (no loop: the street through the hatch) | | | | was silent |
| the tobacconist (P-KIOSK3) | a lighter, a pack, change, the scales | | | | was silent |
| the florist (P-KIOSK4) | paper round the stems, scissors, the watering can, change | | | | was silent |
| the ticket kiosk (P-KIOSK5) | the punch (2 in 4), change, the ledger | | | | was silent |
| the department store, the cafes, the bars, the bakeries, the fish shops | as before | | | | from a random point of their loop now, wandering |
| the bridge house (P-BRIDGEHOUSE) | the lifts in their shaft -50.4, a telephone, a pencil, papers, the lift's bell, a stamp every 12-35 s | | | the corridor's clock | was silent |
| the sea wall's open flats (W2..W5, ten) | a kitchen clock -58, cups, the tap, a radio tune, a kettle now and then every 30-80 s | the fridge, the house settling | rain on the window (0.6) | | was silent |
| the blocks of flats | the neighbour's radio | the fridge, now and then the house settling or a tap upstairs (every 1-3 min) | | | the night was a 9.5 s hum alone |

Listen: `Dev.Tp city.p_market` at `Dev.Do time.morning` (9-12): voices and the scales under the shell; then
`city.w1_u09` (the barber's): snips; `city.w1_u06`: a music box now and then; `city.w1_u04`: the clock and the
stitching machine; `city.p_kiosk3`: a lighter tried. Walk along the W1 row (`city.w1_u05` -> `u06` -> `u07`): each unit
changes over a second and a half, the hush never restarting at the same place. `city.w2_d025` at `Dev.Do time.night`:
the fridge, once in a while a creak.

### Akademgorodok

| condition | was | now |
|---|---|---|
| clear summer 9 / 13 / 20 h | the town's murmur -39.5 the loudest layer at all three (as at the market) | -45.5: the leaves -45.8 / -41.7 and the steps lead |
| a still summer night | the murmur -55.1 | -61.2, the crickets |
| rain, fog | the murmur -39.5 next to the rain | -45.5 under it |
| clear winter | the murmur -39.5 over a -57 bed | -45.5 over it: the snow's hush and the steps on it |

Listen: `Dev.Do transport.academ`, out of the station and into the lanes at noon: the far town fainter than at the
diner's door a minute away (the diner is 160 m out: the town's own there).

### The forest, the orchard, the ravine

| place | was | now |
|---|---|---|
| the old orchard (clear summer 13 h) | the murmur -39.5 over leaves -37.2 most of the day | -45.2: the leaves and the grass lead (the bees are data only, not made) |
| the spring's ravine | the murmur -39.9 the loudest layer in 15 of 24 place-hours | 7 of 24; -45.9 |
| the forest's edge, deep in it | -41.7 / -45.5 | -47.7 / -51.5 |

Listen: `Dev.Tp old_orchard` and `Dev.Tp spring_ravine` at noon: leaves and your steps on the litter, the town a hint.

### The North: the Severny reserve, the Fumarole Valley, the cone

| place | to the cone | rumbles an hour, day / night | a rumble's peak over the bed | same-take loops in step, was -> now |
|---|---|---|---|---|
| the gate, the hut | 1.2-1.3 km | 0 / 0 | - | - |
| the meadows | 980 m | 1.0 / 1.3 | -40.2 over -51.3 | - |
| the old cone, the camp | 780-820 m | 1.6-2.0 / 2.1-2.5 | -38..-38.5 | - |
| the snowfield, the rim, the lava field | 340-390 m | 8.4-9.5 / 10.5-11.9 | -35.4..-35.8 | - |
| the saddle, the spring | 220-270 m | 11-12 / 14-15 | -34.7..-35.1 | the spring's steam and pots: 0 -> 0 |
| the Fumarole Valley | 190 m | 12 / 15 | -35.2 | 24 -> 0 (3 vents, 7 steams, 4 pots) |
| the crater | 20 m | 12 / 15 | -34.1 | 16 -> 0 (5 vents, 4 steams) |

Rain and snow: the grumble the same (the wind above 8 m/s covers it, nothing at 14); the fumaroles' loops as before
under it. The river (`north_river`, its own take since the Mac's import) and the camp's fire unchanged but for the
fire's own start and pitch.
Listen: `Dev.Tp north_fumaroles` at noon, calm (`lyud.Weather.Preset clear`): the vents each a hiss of its own, not a
chorus in step; wait a few minutes: a deep far roll from the cone's side (left or right as you face), like thunder
behind the hills but softer and with no crack. `Dev.Tp north_hut`: never. `Dev.Tp north_camp` at night: once in a
while.

### Topi

Unchanged: the heartbeat and the Ural's hum are his own loops (one each, `ULyudTopiMind`), the music held there; they
start at their first second on purpose (the heartbeat begins with a beat). Nothing silent or alike found.

### The main interiors

| place | day | night | rain | shut | was -> now |
|---|---|---|---|---|---|
| the school (P-SCHOOL) | the corridors' hush -46.1, chalk behind a door (2 in 5), a pencil, exercise books every 9-26 s | | | the corridor's clock -58 | was the station's hush alone -43.4 (as the clinic, the sanatorium, both clubs, the hall) |
| the clinic (P-CLINIC) | the lamps' and the lift's hum -47.3, the reception's phone, a tray, a card, a door every 12-35 s | | | the clock | was the hush alone |
| the Druzhba sanatorium | the lounge talking low -44.4, table tennis, tea glasses, a radio, the lift's bell every 8-22 s; carpet | 22-7: the corridors' hush -52.2, a door, the lift every 40-120 s | | | was the hush alone day and night, linoleum |
| the Rassvet and the Cog clubs | the hall's hush -45.1, chess pieces, table tennis next door, the parquet, papers every 8-24 s; boards | | | the clock | was the hush alone |
| the vaulted community hall (P-HALL) | the big room's hush -43.4, a far door, the boards, papers every 22-65 s | | | the clock | was the hush alone, silent when shut |
| the library (P-LIBRARY), the book stalls | the hush -48.6, pages (2 in 4), a pencil, a sheaf squared every 10-30 s | | rain on the tall windows (0.7) | the clock | was one page every 14-40 s, silent when shut |
| the sports and culture centre | a ball (2 in 5), table tennis (2 in 5), the whistle every 4-11 s | | | | was the ball alone |
| the restaurant «Янтарь», the cinema | their own loops as before | | | | the kitchen's loops from their own points |

Listen: `Dev.Tp city.p_school` at `Dev.Do time.noon`: chalk on a board somewhere, a pencil; then `city.p_clinic`: a
fluorescent hum, the phone dialled; `city.p_sanatorium`: table tennis and tea glasses, soft steps on the carpet;
`Dev.Do time.night` there: a hush, a door far off; `city.p_club2`: chess pieces; `city.p_library` in the rain: pages
and the rain on the windows. `Dev.Do time.night` in the library or the school (if it lets you stay): one clock ticking.

## Cost and risks

- Performance: no per-frame work added. The room tone's wander is a subtraction per pick (5 Hz) and an `AdjustVolume`
  every 7-16 s; the cone's clock is one more Poisson check in the 1 Hz far update; `Vary` is two `FRand`s at a loop's
  start. The new tones load four more loop assets once when the interiors file is adopted (`cat_purr` 7.5 s,
  `radio_static` 8 s, `lift_hum` 7.5 s, `ship_creak` 12 s; mono): 11 distinct tone loops, was 7. The one-shots are
  pools the soundscape already has, under their pools' concurrency (6 each) and the tone's one at a time; the Sailing
  and Winter ones (`whistle_short`, `wood_creak`, the boathouse's, `steam_hiss`) load with their lazy group on first use,
  as the sport hall's ball did.
- Compile risks (written blind, Mac clang): `USoundWave::Duration` read through `Cast<USoundWave>` (LyudSoundscape.cpp,
  LyudCityThings.cpp: `Sound/SoundWave.h` included); `UAudioComponent::PitchMultiplier` read in LyudFumarole.cpp;
  `EAudioComponentPlayState::FadingIn`; the private header `Audio/SoundscapePlaces.h` included from Private/City (as
  other Private headers are across folders). The new `AttachLoop` and `Strike` parameters are defaulted: every other
  caller compiles as it was.
- Open: the restaurant's room and the cinema were not changed (round 1222 and their own branches own them); the beer
  and the dumpling bars, the bakery and the pasty bar still share their tones (same kind); the pier lighthouse's purr is
  heard all over its plot (a 2D tone), not at one cat; a kiosk's one-shots come from 2-5 m round the hero like a room's,
  not from its hatch; the fair's canopy has no tone (its stalls' loops are its sound); `radio_wall` (the flats) and
  `tannoy_chime` (the store) still wait for their own takes.
