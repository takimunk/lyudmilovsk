# Sound backlog: what plays nothing, and what stands in

`python3 tools/city/silent_sounds_audit.py` (add `--all` for the sounds that do play) lists every sound id the game names
(the town's acts and room tones through `tools/city/interiors.py`, C++ string literals handed to
`ULyudSoundscapeSubsystem::PlayEffect` / `AttachLoop`, literal `/Game/Audio` paths, data JSON) and whether it plays.
How an id plays: docs/sound.md; the town's `sound_alias`: docs/city_interiors.md "Room tones".

Nothing here is made yet. Paid generation (ElevenLabs through `tools/gen_sounds.py`) waits for Dima's OK; most ids
already have a prompt in `audio/sounds.json` (group `city` or `fishing`), so making one is `gen_sounds.py --sfx <id>`,
then `unreal/scripts/import_audio.py`. An id with an alias needs no data change when its sound arrives: the act's own
id wins by itself once its asset is imported, and the alias line in `tools/city/content/talk.json` can go.

## 1. Silent: no sound and no fair stand-in (the town's acts)

Interactions people use; each plays nothing now.

**Sport and games**
- `pingpong_ball`: a celluloid ball ticking on a table and a bat, two or three hits (table tennis, 5 acts).
- `foosball_rattle`: rods spun, the little ball cracking against the plastic men and the goal (2 acts).
- `weights_clank`: iron plates knocking on a barbell set down on its rack (4 acts).
- `footsteps_run`: trainers running a few strides on a gym floor or a cinder track (3 acts; the procedural steps are
  the hero's own, not a pool).

**School, office, art**
- `chalk`: a stick of chalk writing a short word on a blackboard, the tap at the end (5 acts).
- `pencil_scratch`: a pencil writing a line in a notebook (10 acts: logs, desks, letters).
- `brush_strokes`: a soft brush laying paint on canvas, two or three strokes (easels, glazing: 4 acts).
- `scissors`: a pair of scissors cutting hair or cloth, three snips (3 acts).
- `plane_wood`: a hand plane shaving a board, a long curling hiss (workbenches, boats: 4 acts).

**Home and machines**
- `kettle_whistle`: a stovetop kettle coming to the boil, the whistle rising (10 acts).
- `sewing_rattle`: a treadle or electric sewing machine running a seam, a fast rattle (6 acts).
- `phone_dial`: a rotary dial turned and running back, a few digits (payphones: 3 acts).
- `projector_whirr`: a 35 mm film projector running, the clatter of the gate and the fan (cinema: 5 acts; a loop).
- `music_box`: a small wind-up music box playing a few bars, slowing (carousels, fortune machines, a cot mobile: 10 acts).

**Music and voices**
- `piano_chord`: an upright piano, one warm chord let ring (6 acts).
- `choir_hum`: a small amateur choir humming one chord in a hall (5 acts).

**Outdoors**
- `birds_morning`: sparrows and tits at a feeder in a school yard, early (1 act). The bird calls of `tools/birdsim`
  are positional and not reachable from an act.
- `leaves_rustle`: a rake drawn through dry fallen leaves (subbotnik raking: 1 act). No prompt in `audio/sounds.json` yet,
  and no pool in `LyudSoundscape.cpp`: needs both (City group).

## 2. Silent: named in C++, plays nothing

No data alias reaches these (a C++ literal plays the id itself). Each already has its pool; it plays once made.
- `camera_flash`: a film camera's shutter and the flash's whine and pop (ULyudPhoto, and 6 photo acts).
- `hanger_clink`: wire hangers knocking on a rail (ULyudLook's wardrobe; the acts use the stand-in `rest_clink`).
- `steam_hiss`: a burst of steam (ULyudKitchen's pot; the acts use `banya_ladle`).
- `ticket_punch`: a conductor's punch biting a paper ticket (the train, the front door; the acts use `sail_cleat_snap`).
- `whistle_short`: one short referee whistle (ULyudBeach's race; the act uses `sail_whistle_short`). Cheapest fix without
  a new sound: ULyudBeach could name `sail_whistle_short` itself.
- `cinema_laugh`: a small cinema hall laughing at a silent comedy (ULyudCinema's newsreel).
- `board_flap`: a split-flap departure board flipping its letters (ALyudStationHall). The pool was missing from
  `LyudSoundscape.cpp`; it is there now, so it plays once made.
- Fishing (ULyudFishing, the kite's reel): `rod_swish`, `float_plop`, `reel_click`, `reel_drag`, `line_snap`,
  `fish_splash`, `fish_flap`, `fish_bag`. Prompts are in `audio/sounds.json` group `fishing`; nothing made.
- Festivals (ALyudFestival loads these by path; no asset, no wav, no prompt): fireworks launch and three booms,
  firecrackers (2), a cheering crowd, a bonfire loop, a drum loop, bells, a crowd loop, two festival music cues
  (`MU_festival_1`, `MU_festival_2`).
- `S_north_river_01` (ALyudNorthRiver): a mountain river over stones, a loop. No asset, no wav.

Imported nowhere but the wav is in `audio/sfx` (no generation needed, only `import_audio.py`): every `Ship`, `Diary`,
`Winter`, `North` sound, `jukebox_click`, `radio_tune`, `vinyl_crackle`, `skate_glide`. The audit counts them as "file".

## 3. Stand-ins (playing now; a proper sound still wanted)

`tools/city/content/talk.json` `sound_alias` points these at the nearest sound there is. Worth making properly, roughly
in order of how often they are heard:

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
| `ticket_punch` (2) | `sail_cleat_snap` | see section 2 |
| `dryer_hum` (1) | `lift_hum` | a salon hood dryer |
| `bicycle_bell`, `dart_thud`, `fire_crackle`, `stage_curtain`, `brush_stroke`, `scoop`, `sea_evening`, `tea_pour`, `whistle_short` (1 or 2 each) | `lift_ding`, `sail_rudder_knock`, `north_campfire`, `sail_sail_roll`, `venik_swish`, `snow_scoop`, `sail_wave_slap_small`, `rest_pour`, `sail_whistle_short` | as named |

## 4. Named but not used anywhere now

- `bag_punch` (act `punching_bag`), `pool_splash` (act `pool`): acts no thing in town does yet.
- `bees_hive`, `frogs_reed`: `Content/Audio/sound_points.json`, data only (docs/sound.md "Sound points").
