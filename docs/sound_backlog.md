# Sound backlog: what plays nothing, and what stands in

`python3 tools/city/silent_sounds_audit.py` (add `--all` for the sounds that do play) lists every sound id the game names
(the town's acts and room tones through `tools/city/interiors.py`, C++ string literals handed to
`ULyudSoundscapeSubsystem::PlayEffect` / `AttachLoop`, literal `/Game/Audio` paths, data JSON) and whether it plays.
How an id plays: docs/sound.md; the town's `sound_alias`: docs/city_interiors.md "Room tones".

## Made procedurally, waiting for the Mac's import

`tools/festival_sounds.py` (numpy, pinned seeds, the same bytes every run, nothing paid) makes these; the wavs and their
sidecars are committed (LFS, like every other procedural group: sailing, north, food) and checked (peak, RMS, no
clipping, loops that wrap without a seam). They play once imported. On the Mac, from the repo root:

```
git pull && git lfs pull
UE="${UE_ROOT:-/Users/Shared/Epic Games/UE_5.8}/Engine/Binaries/Mac/UnrealEditor-Cmd"
IMPORT_ONLY=audio/sfx/festival/ "$UE" "$PWD/unreal/Lyudmilovsk/Lyudmilovsk.uproject" -run=pythonscript -script="$PWD/unreal/scripts/import_audio.py" -unattended -nosplash
IMPORT_ONLY=audio/sfx/city/ "$UE" "$PWD/unreal/Lyudmilovsk/Lyudmilovsk.uproject" -run=pythonscript -script="$PWD/unreal/scripts/import_audio.py" -unattended -nosplash
IMPORT_ONLY=audio/sfx/animals/bees_hive "$UE" "$PWD/unreal/Lyudmilovsk/Lyudmilovsk.uproject" -run=pythonscript -script="$PWD/unreal/scripts/import_audio.py" -unattended -nosplash
IMPORT_ONLY=audio/sfx/animals/frogs_reed "$UE" "$PWD/unreal/Lyudmilovsk/Lyudmilovsk.uproject" -run=pythonscript -script="$PWD/unreal/scripts/import_audio.py" -unattended -nosplash
```

(`audio/sfx/city/` takes both generators' town sounds; the animals' two are named so the paid dog and cat takes are
left alone.) Then build the C++ (2026-12-11: seven new pools in `LyudSoundscape.cpp`, and the room tones' loops load
through `LoadOrStandIn`), run the game into the library (`reading_room`), the store (`store_floor`, the tannoy), a
block of flats (`flat_radio`) and the keeper's room on the promenade (`clock_room`), and listen.

then commit the new `Content/Audio/Festival/*.uasset` and `Content/Audio/City/S_*.uasset`, drop the festival ids' lines
from `Content/City/sound_alias.json` (the audit says which have a sound of their own) and run
`python3 tools/city/silent_sounds_audit.py`. To change a sound: edit its recipe, `python3 tools/festival_sounds.py --out
/tmp/snd` and listen, then run it without `--out` and re-import.

- Festival (`/Game/Audio/Festival`): `firework_launch` (2), `firework_boom` (3), `firecrackers` (2), `cheer`,
  `bonfire_loop` (loop), `drums_loop` (loop), `bells`, `crowd_loop` (loop). Section 2's stand-ins for these go once
  imported. (`MU_festival` is music and still wants the paid generator.)
- Town, `tools/town_sounds.py` (2026-12-11, `/Game/Audio/City` and `/Game/Audio/Animals`; 36 ids, 88 takes, 270 s;
  `python3 tools/town_sounds.py --list` names each and what it replaces, `--check` re-measures the files). One-shots
  peak at -3.5 .. -12 dBFS like the festival's and the city's (one per kind of thing: a punch -4, a chess piece -7, a
  brush -11), loops sit at -30 .. -32 dBFS RMS (`radio_wall`, `bees_hive`, `frogs_reed`) and the clock peaks at -9
  (sparse, like `sail_stopwatch`):
  - section 1's silent ones: `bag_punch` (3), `foosball_rattle` (3), `weights_clank` (3), `footsteps_run` (2: a gym
    floor, a cinder track), `brush_strokes` (2), `plane_wood` (3), `piano_chord` (3: C, F, Am add9 on an out-of-tune
    upright), `choir_hum` (2: F major, D minor, eleven voices), `birds_morning` (2), `leaves_rustle` (3, new pool),
    `pool_splash` (3, new pool), `bees_hive` and `frogs_reed` (loops, new `Animals` pools; still played by nothing: the
    sound points have no reader, docs/sound.md);
  - stand-ins replaced (sections 2 and 3): `stamp_thump`, `drawer_slide`, `chess_piece`, `ball_bounce`, `hanger_clink`,
    `mat_thud`, `dart_thud`, `billiard_click`, `air_rifle`, `slide_click`, `scale_clunk`, `paper_tear`,
    `sheets_rustle`, `board_flap`, `morse_beep` (3 each), `tv_hiss`, `camera_flash`, `wind_soft` (2 each),
    `washer_hum`, `dryer_hum` (1 each), `clock_tick` (an 8 s loop, tick and tock once a second);
  - new: `tannoy_chime` (2: G-E-C down, C-E-G-C up, through a ceiling horn; the store's tone `store_floor`) and
    `radio_wall` (a 30 s loop: a dance band through a brick wall, mostly bass and beat; the flats' tone `flat_radio`,
    `tone_by` "residential").

  Until the Mac imports them nothing goes quiet: interiors.py now hands the acts their own ids (the wav is there), and
  `Content/City/sound_alias.json` keeps each one's old stand-in for the soundscape (`Pick`; the room tones' loops go
  through `LoadOrStandIn` too, so `clock_room` keeps the stopwatch). `silent_sounds_audit.py` lists them as "wait for
  the import"; once imported it says "drop them from the table": take those lines out (and the same ids' lines in
  `tools/city/content/talk.json` `sound_alias`). Nobody has listened to these yet: do it before or right after the
  import, and tune a recipe that sounds wrong (`--out /tmp/snd --only <id>`).
- The bicycle rounds (`/Game/Audio/Rounds`, `tools/rounds_sounds.py`; import with `IMPORT_ONLY=audio/sfx/rounds/`):
  `door_bell` (2: a flat's trembler bell heard from the landing), `paper_land` (3: a folded paper on concrete, on a mat,
  off the door's panel). Played by `ULyudRounds`; their stand-ins (`lift_ding`, `food_wrap`) go from
  `Content/City/sound_alias.json` once imported.
- Town (`/Game/Audio/City`, section 1): `pingpong_ball` (3), `chalk` (3), `pencil_scratch` (3), `scissors` (3),
  `kettle_whistle` (2), `phone_dial` (2), `projector_whirr` (loop), `music_box` (2: Brahms's Lullaby, "Twinkle,
  twinkle"), `sewing_rattle` (3). Their prompts in `audio/sounds.json` stay for a better take later; `gen_sounds.py --sfx
  <id>` would overwrite the procedural files.

Why the festival's were silent: the generator was written but never run, so there were no wavs to import; its drum loop
also cut the last bar's ring off at the seam (now folded back onto the start) and the noise loops dipped at the seam
(now an equal-power crossfade).

What is still a stand-in or silent after 2026-12-11 is in the sections below (the **Made** marks say what the two
generators cover); the rest wants recordings or the paid generator. Paid generation (ElevenLabs through `tools/gen_sounds.py`) waits for Dima's OK; most ids
already have a prompt in `audio/sounds.json` (group `city` or `fishing`), so making one is `gen_sounds.py --sfx <id>`,
then `unreal/scripts/import_audio.py`. An id with an alias needs no data change when its sound arrives: the act's own
id wins by itself once its asset is imported, and the alias line in `tools/city/content/talk.json` can go.

## 1. Silent: no sound and no fair stand-in (the town's acts)

Interactions people use; each plays nothing now (the **Made** ones until the Mac imports them).

**Sport and games**
- `pingpong_ball`: a celluloid ball ticking on a table and a bat, two or three hits (table tennis, 5 acts). **Made** (`tools/festival_sounds.py`, wav committed; plays once imported, see the top).
- `foosball_rattle`: rods spun, the little ball cracking against the plastic men and the goal (2 acts). **Made** (`tools/town_sounds.py`, 2026-12-11).
- `weights_clank`: iron plates knocking on a barbell set down on its rack (4 acts). **Made** (`tools/town_sounds.py`, 2026-12-11).
- `footsteps_run`: trainers running a few strides on a gym floor or a cinder track (3 acts; the procedural steps are
  the hero's own, not a pool). **Made** (`tools/town_sounds.py`, 2026-12-11).

**School, office, art**
- `chalk`: a stick of chalk writing a short word on a blackboard, the tap at the end (5 acts). **Made** (`tools/festival_sounds.py`, wav committed; plays once imported, see the top).
- `pencil_scratch`: a pencil writing a line in a notebook (10 acts: logs, desks, letters). **Made** (`tools/festival_sounds.py`, wav committed; plays once imported, see the top).
- `brush_strokes`: a soft brush laying paint on canvas, two or three strokes (easels, glazing: 4 acts). **Made** (`tools/town_sounds.py`, 2026-12-11).
- `scissors`: a pair of scissors cutting hair or cloth, three snips (3 acts). **Made** (`tools/festival_sounds.py`, wav committed; plays once imported, see the top).
- `plane_wood`: a hand plane shaving a board, a long curling hiss (workbenches, boats: 4 acts). **Made** (`tools/town_sounds.py`, 2026-12-11).

**Home and machines**
- `kettle_whistle`: a stovetop kettle coming to the boil, the whistle rising (10 acts). **Made** (`tools/festival_sounds.py`, wav committed; plays once imported, see the top).
- `sewing_rattle`: a treadle or electric sewing machine running a seam, a fast rattle (6 acts). **Made** (`tools/festival_sounds.py`, wav committed; plays once imported, see the top).
- `phone_dial`: a rotary dial turned and running back, a few digits (payphones: 3 acts). **Made** (`tools/festival_sounds.py`, wav committed; plays once imported, see the top).
- `projector_whirr`: a 35 mm film projector running, the clatter of the gate and the fan (cinema: 5 acts; a loop). **Made** (`tools/festival_sounds.py`, wav committed; plays once imported, see the top).
- `music_box`: a small wind-up music box playing a few bars, slowing (carousels, fortune machines, a cot mobile: 10 acts). **Made** (`tools/festival_sounds.py`, wav committed; plays once imported, see the top).

**Music and voices**
- `piano_chord`: an upright piano, one warm chord let ring (6 acts). **Made** (`tools/town_sounds.py`, 2026-12-11).
- `choir_hum`: a small amateur choir humming one chord in a hall (5 acts). **Made** (`tools/town_sounds.py`, 2026-12-11).

**Outdoors**
- `birds_morning`: sparrows and tits at a feeder in a school yard, early (1 act). The bird calls of `tools/birdsim`
  are positional and not reachable from an act. **Made** (`tools/town_sounds.py`, 2026-12-11).
- `leaves_rustle`: a rake drawn through dry fallen leaves (subbotnik raking: 1 act). No prompt in `audio/sounds.json` yet,
  and no pool in `LyudSoundscape.cpp`: needs both (City group). **Made** (`tools/town_sounds.py`, 2026-12-11).

## 2. Named in C++: stand-ins from the C++ table (playing now; the real sound still wanted)

The town's `sound_alias` doesn't reach a C++ literal, so the soundscape has a table of its own,
`unreal/Lyudmilovsk/Content/City/sound_alias.json` (read once when the world starts, `ULyudSoundscapeSubsystem::LoadAliases`):
a pool with no sound plays its stand-in's (`Pick`, so every `PlayEffect` / `AttachLoop`, and the town's acts whose id the
data leaves as it is, like `camera_flash`), and a `/Game/Audio` path with no asset that a feature loads through
`LoadOrStandIn` plays the stand-in of the id it names (`S_<id>_NN` -> `<id>`, `Music/MU_<name>_<n>` -> `MU_<name>`). The
audit marks these "alias (C++ table)" and checks the table (every stand-in a pool that plays; ids that now have a sound
of their own, to drop). When the real sound is imported it wins by itself: take its line out of the table.

Every one of these is a stand-in, still to be replaced by the real sound (2026-12-11: `camera_flash`, `hanger_clink`,
`board_flap` are made by `tools/town_sounds.py` and the festival's by `tools/festival_sounds.py`: their lines go once
imported):

| id (where) | stand-in | the sound wanted |
|---|---|---|
| `camera_flash` (ULyudPhoto, 6 photo acts) | `sail_megaphone_click` | a film camera's shutter, the flash's whine and pop |
| `hanger_clink` (ULyudLook's wardrobe) | `rest_clink` | wire hangers knocking on a rail |
| `steam_hiss` (ULyudKitchen's pot) | `banya_ladle` | a burst of steam |
| `ticket_punch` (the train, the front door) | `sail_cleat_snap` | a conductor's punch biting a paper ticket |
| `whistle_short` (ULyudBeach's race) | `sail_whistle_short` | one short referee whistle |
| `cinema_laugh` (ULyudCinema's newsreel) | `sail_crowd_cheer` | a small cinema hall laughing at a silent comedy |
| `board_flap` (ALyudStationHall) | `sail_block_run` | a split-flap departure board flipping its letters |
| `rod_swish` (ULyudFishing) | `venik_swish` | a rod whipped through the air on the cast |
| `float_plop` | `sail_wave_slap_small` | a float landing on still water |
| `reel_click` (and the kite's reel) | `sail_block_click` | a reel's ratchet clicking |
| `reel_drag` | `sail_sheet_run` | a reel's drag screaming as a fish runs |
| `line_snap` | `sail_batten_pop` | a taut line snapping |
| `fish_splash` (and ULyudBeach) | `swim_stroke` | a fish thrashing at the surface |
| `fish_flap` | `sail_alu_slap` | a fish flapping on the boards |
| `fish_bag` | `food_wrap` | a fish slid into a bag |
| `firework_launch` (ALyudFireworks) | `sail_start_clap` | a shell's thump and whistle going up |
| `firework_boom` (3 takes) | `sail_gybe_slam` | a shell bursting far off, the echo |
| `firecrackers` (ALyudFirecrackers, 2) | `sail_start_clap` | a string of firecrackers |
| `cheer` (after the fireworks) | `sail_crowd_cheer` | a big crowd cheering on a beach |
| `bonfire_loop` (ALyudBonfire) | `north_campfire` | a big bonfire roaring, a loop |
| `drums_loop` (a festival phase) | `sail_fanfare` | folk drums by a stage, a loop |
| `bells` (a festival phase) | `sail_bell_double` | church or festival bells |
| `crowd_loop` (a festival phase) | `rest_room` | a square's crowd murmuring, a loop |
| `MU_festival` (`MU_festival_1`, `_2`: the festival tune) | `rest_music` | two festival tunes, about two minutes each |
| `north_river` (ALyudNorthRiver) | `sail_hull_chuckle` | a mountain river over stones, a loop |

The fishing ids have prompts in `audio/sounds.json` group `fishing`; the festival's and the river's have no prompt yet.
`banya_ladle`, `venik_swish` and `north_campfire` are wavs not imported yet (below): those stand-ins play once imported.

Imported nowhere but the wav is in `audio/sfx` (no generation needed, only `import_audio.py`): every `Ship`, `Diary`,
`Winter`, `North` sound, `jukebox_click`, `radio_tune`, `vinyl_crackle`, `skate_glide`. The audit counts them as "file".

## 3. Stand-ins (playing now; a proper sound still wanted)

`tools/city/content/talk.json` `sound_alias` points these at the nearest sound there is. Worth making properly, roughly
in order of how often they are heard. 2026-12-11: `tools/town_sounds.py` made `wind_soft`, `sheets_rustle`,
`stamp_thump`, `scale_clunk`, `drawer_slide`, `chess_piece`, `hanger_clink`, `clock_tick`, `ball_bounce`, `morse_beep`,
`billiard_click`, `tv_hiss`, `paper_tear`, `mat_thud`, `slide_click`, `air_rifle`,
`washer_hum`, `dryer_hum`, `dart_thud` (see the top); still stand-ins: `wood_creak`, `waltz`/`dance_square`/`brass_band`
(music), `sack_rustle`, `wheel_hum`/`bike_whirr`, `ring_clink`, `tape_hiss`, `tap_water`, `steam_hiss`, `water_sip`,
`school_bell`, `mic_feedback`, `train_clack`, `ticket_punch` and the 1-2 act ones in the last row:

| id | stand-in | the sound wanted |
|---|---|---|
| `wind_soft` (53 acts) | `sail_flag_light` | a soft breeze at a high window or a viewpoint |
| `sheets_rustle` (31) | `sail_sail_roll` | bedsheets and a blanket turned back |
| `stamp_thump` (25) | `sail_rudder_knock` | a rubber stamp pressed on paper on a wooden counter |
| `scale_clunk` (20) | `rest_tray` | a shop or clinic scale's pan and weights settling |
| `drawer_slide` (19) | `lift_doors` | a wooden drawer pulled open on runners |
| `chess_piece` (18) | `sail_block_click` | a wooden chess piece set down on the board |
| `hanger_clink` (15) | `rest_clink` | wire hangers on a rail |
| `clock_tick` (14, and the `clock_room` tone's loop) | `sail_stopwatch` | a wall clock ticking once a second (the stopwatch ticks five times a second) |
| `ball_bounce` (13, and the `sport_hall` tone) | `sail_bump_plastic` | a basketball bounced on a hall floor |
| `wood_creak` (12) | `sail_mast_creak` | a wardrobe door or a stair creaking |
| `waltz` (9), `dance_square` (2), `brass_band` (1) | `rest_music` | a waltz on an old record; a brass band on the promenade |
| `morse_beep` (9) | `radio_pips` | a morse key keying a tone |
| `sack_rustle` (9) | `food_wrap` | a flour sack rustled and set down |
| `wheel_hum` (9), `bike_whirr` (8) | `freewheel` | a wheel or a potter's wheel spinning; an exercise bike pedalled |
| `ring_clink` (8) | `rest_clink` | a rope ring landing on a peg |
| `tv_hiss` (7), `tape_hiss` (1) | `radio_static` | an old valve TV's hiss; a reel tape running |
| `paper_tear` (7) | `food_wrap` | a ticket or a lottery strip torn off |
| `tap_water` (6) | `sail_hose` | a tap run into a sink |
| `steam_hiss` (6) | `banya_ladle` | steam from an oven or a hot towel |
| `water_sip` (6) | `food_swallow` | a sip from a fountain or a cup |
| `mat_thud` (5) | `sail_bump_wood` | landing on a gym mat |
| `school_bell` (5) | `xing_bell` | a school's electric bell |
| `mic_feedback` (4) | `sail_megaphone_squeal` | a microphone's squeal |
| `slide_click` (4) | `sail_cleat_snap` | a slide projector's carousel advancing |
| `air_rifle` (3) | `sail_start_clap` | a fairground air rifle's crack and the tin target's ping |
| `billiard_click` (3) | `rest_clink` | billiard balls clicking |
| `washer_hum` (3) | `vending_hum` | a washing machine churning |
| `train_clack` (2) | `joint` | a toy train on its track |
| `ticket_punch` (2) | `sail_cleat_snap` | see section 2 (the C++ table has the same stand-in) |
| `dryer_hum` (1) | `lift_hum` | a salon hood dryer |
| `bicycle_bell`, `dart_thud`, `fire_crackle`, `stage_curtain`, `brush_stroke`, `scoop`, `sea_evening`, `tea_pour`, `whistle_short` (1 or 2 each) | `lift_ding`, `sail_rudder_knock`, `north_campfire`, `sail_sail_roll`, `venik_swish`, `snow_scoop`, `sail_wave_slap_small`, `rest_pour`, `sail_whistle_short` | as named |

## 4. Named but not used anywhere now

- `bag_punch` (act `punching_bag`), `pool_splash` (act `pool`): acts no thing in town does yet. Made and pooled
  2026-12-11 (`tools/town_sounds.py`), so they play the day a thing uses them.
- `bees_hive`, `frogs_reed`: `Content/Audio/sound_points.json`, data only (docs/sound.md "Sound points"). Made and
  pooled 2026-12-11 (`tools/town_sounds.py`, loops); still no reader of the sound points in C++.
