# Silent sounds, 2026-12-22: what the game names and the soundscape cannot play

Branch `interact-1222-sounds` from main `1659d118`. Only the alias data changed (`Content/City/sound_alias.json`,
`tools/city/content/talk.json` `sound_alias` and the `interiors.json` it writes). No audio was added. The audit
(`tools/city/silent_sounds_audit.py`) now checks the stand-ins too.

## How a sound id reaches the speakers (and why so many were silent)

- An act's sound, a game's hit/miss/end and a tone's shot are **one-shots**: `ULyudCityThings` hands them to
  `ULyudSoundscapeSubsystem::PlayEffect`, which is `UGameplayStatics::PlaySoundAtLocation`, fire and forget. A tone's loop is
  loaded once through `LoadOrStandIn` and kept on the 2D tone component. C++ features use `PlayEffect` (one-shot) or
  `AttachLoop` (a loop on a component), and a few load `/Game/Audio/...` paths themselves.
- `Pick(id)` plays the pool's own takes. A pool with no takes plays its line in `Content/City/sound_alias.json`. That is one
  step only, and the stand-in must itself have takes.
- `tools/city/content/talk.json` `sound_alias` is applied earlier, by `interiors.py`, and only when the id has **neither an
  asset nor a wav in audio/sfx**. An id whose wav is committed (or generated on the Mac) is written into `interiors.json`
  as it is. At runtime it then has no takes, because **only an imported `.uasset` plays**. It stays silent unless the C++
  table has a line for it.
- `Content/Audio` in git has no `City`, `Diary`, `Ship`, `North`, `Winter`, `Nature`, `Rounds` or `Festival` folder. Every
  pool in those groups was silent: 255 reading acts, the 126 leafing acts and the diary's own page turns among them
  (`diary_page`, `diary_pages`). The audit's "file" status means "plays once imported", not "plays".
- Whether a sound is a loop comes from the asset itself, which is imported looping when its sidecar says `"loop": true`. A
  looping asset given to `PlayEffect` has no component and no handle, so nothing can stop it. Depending on the engine it
  either plays on forever where it was started, piling up one more every time the act is used, or it is refused. Neither
  is right. Twelve stand-ins in the two tables were loops for one-shot acts (`wind_soft` -> `sail_flag_light` on 69 acts,
  `bike_whirr`/`wheel_hum` -> `freewheel`, `purr` -> `cat_purr`, `waltz` -> `rest_music`, `tap_water` -> `sail_hose`...),
  and one was a one-shot for a loop (`drums_loop` -> `sail_fanfare`).

## Numbers

This counts every id that reaches the soundscape from code or data and has no imported asset of its own: `interiors.json`
acts, games and tones, C++ literals, `/Game/Audio` paths loaded through `LoadOrStandIn`, and `sound_points.json`.

- **Before:** 56 ids played nothing (about 560 act uses, the diary's page turns, the North's four loops, the ship, winter
  play). Another 13 played a stand-in of the wrong kind (about 170 act uses).
- **After:** 15 ids that were silent now have a stand-in: the 14 new lines in the table below, plus `scoop`, whose old
  stand-in `snow_scoop` is not imported. 5 ids were moved to a stand-in of the right kind. 12 ids that were playing a loop
  as a one-shot are now silent on purpose. 54 ids play nothing; they are listed under "Left silent" below.
- `python3 tools/city/silent_sounds_audit.py --strict`: 0 stand-ins of the wrong kind (21 at `1659d118`, where it exits
  1). `interiors.py --check` passes. `tools/citysim/run.sh` passes 761 of 761. `tools/check_data.py` has 1 problem, the
  37 item icons, which is the same at `1659d118` and has nothing to do with sound.

## Stand-ins added or changed

C++ = `Content/City/sound_alias.json`; data = `talk.json` `sound_alias`, written into `interiors.json`. Every stand-in is an
imported pool of the same kind. It wins only while the id has no asset of its own, so importing the real sound retires
it with no data change.

| id | callers (mode) | stand-in | why |
|---|---|---|---|
| `diary_page` | 255 acts (reading a book or paper, `peek_mailbox`, shelves), `SLyudDiary` page turn, `CityThingsModel` shelves, `LyudCityThings` books (one-shot) | `rest_menu` (C++) | a leather menu folder opening and the paper shifting inside: the only imported paper-handling sound. The Diary wavs are committed but not imported |
| `diary_pages` | 126 acts (`paper_rustle`: notes, letters, cutting), the diary leafing several sheets (one-shot) | `rest_menu` (C++) | as above |
| `diary_open`, `diary_close` | `ULyudGameScreen` opening and shutting the diary (one-shot) | `rest_menu` (C++) | a folder's creak-flap, close to a notebook's cover |
| `diary_take` | the diary taken out, `LyudHandOff` an item handed over, `LyudFood` unwrapped food taken, `LyudFairToys` a toy (one-shot) | `rest_menu` (C++) | a soft leather-and-paper handling sound. A neutral "take" until the Diary group is imported |
| `ship_creak` | 12 acts (`farlight_launch_*`, `px_bollard`, `px_lantern`...) (one-shot) | `sail_mast_creak` (C++) | a wooden groan under load. `ship_creak`'s own asset is a **loop** (the cruise ship loads it itself, with no `Pick`), so these acts need a one-shot of their own: see "Content to fix" |
| `ship_bell` | acts `farlight_bell`, `ship_bell`, `ship_muster` (one-shot) | `sail_bell_single` (C++) | the yacht school's bell, one stroke: the same kind of brass bell |
| `ship_hum` | tone `ship_room` (loop) | `lift_hum` (C++) | a low steady machine hum in a small room (a loop for a loop). The diesel itself is still wanted |
| `radio_wall` | tone `flat_radio` (loop) | `rest_music` (C++) | quiet music from another room, a loop. The tone plays it at 0.1, as if through a wall (the wanted sound is mostly bass and beat) |
| `jukebox_click` | acts `jukebox`, `jukebox_records`, `hall_stage_lights`, one more (one-shot) | `lift_start` (C++) | a relay click and a motor starting: a jukebox's mechanism. **Check by ear**, and for the stage lights' switch too |
| `phone_dial` | acts `payphone`, `tch_call`, `xk1_phone` (one-shot) | `sail_block_run` (C++) | a ratchet's fast click train, like a rotary dial running back. **Check by ear** |
| `banya_door` | `ULyudWinterPlay` the banya's door (one-shot) | `rest_door` (C++) | a door's latch, swing and close |
| `pool_splash` | act `pool` (one-shot; no thing uses it yet) | `swim_stroke` (C++) | a swimming stroke's splash |
| `bag_punch` | act `punching_bag` (one-shot; no thing uses it yet) | `sail_bump_wood` (C++) | a dull heavy thud, the same as `mat_thud` |
| `school_bell` | acts `school_bio_lesson`, `school_desk`, `school_handbell`, `school_lesson_day`, one more (one-shot) | `sail_bell_double` (data, C++) | the yacht school's lesson bell, ding-ding. It was the level crossing's `xing_bell`, a **loop** |
| `tap_water` | acts `farlight_tank`, `pu_barber_sink`, `ship_shower`, `ship_shower_bench`, two more (one-shot) | `rest_pour` (data, C++) | water running into a glass for about 2.5 s. It was `sail_hose`, a **loop** |
| `purr` | 9 cat acts (`bakery_cat_basket`, `pu_cafe_cat`, `riser1_cat`...) (one-shot) | `cat_meow` (data) | the cat answers being stroked. `cat_purr` is a **loop** |
| `brass_band` | act `pev_band_listen` (one-shot) | `sail_fanfare` (data) | three trumpets, a brass sting. It was `rest_music`, a **loop** |
| `scoop` | act `job_cafe_scoops` and its hit (one-shot) | `rest_clink` (data) | a spoon on china for the ice-cream scoop. It was `snow_scoop`, which is not imported, so it was silent |

The C++ table also got lines that copy the data's stand-ins for the town's pooled ids that have no asset: `bicycle_bell`,
`chess_piece`, `drawer_slide`, `mic_feedback`, `ring_clink`, `sack_rustle`, `scale_clunk`, `sheets_rustle`,
`stage_curtain`, `stamp_thump`, `train_clack`, `water_sip`, `wood_creak` (and `school_bell`, `tap_water`). Wherever
`interiors.json` is written with those ids' wavs present (on the Mac, after `tools/town_sounds.py` and the like), the act
keeps its own id. Without these lines it would go silent until the import.

Lines removed from the C++ table: `wind_soft`, `tv_hiss`, `washer_hum`, `dryer_hum` (loops for one-shots) and `drums_loop`
(a one-shot fanfare for the festival's drum loop, which the festival restarts whenever it stops). Removed from the data:
`wind_soft`, `wheel_hum`, `bike_whirr`, `tv_hiss`, `tape_hiss`, `washer_hum`, `dryer_hum`, `fridge_hum`, `waltz`,
`dance_square`, `pan_sizzle`, `fire_crackle` (loops for one-shots; `fire_crackle`'s `north_campfire` isn't even imported).

## Left silent: no honest stand-in (the real sound wanted)

"wav" means a wav is committed in `audio/sfx` and only the Mac's import is missing (`IMPORT_ONLY=audio/sfx/<group>/` with
`unreal/scripts/import_audio.py`, then commit the `.uasset`s). "made" means a generator script exists but its wav is
not committed. "none" means nothing has been made.

| id | callers | why nothing stands in | the sound wanted | state |
|---|---|---|---|---|
| `wind_soft` | 69 acts (portholes, windows, viewpoints, `cap3_thermo`...) | every wind pool is a loop | a soft gust at a window, a one-shot of 2-3 s | made (`town_sounds.py`) |
| `radio_tune` | 33 acts (radios, `okafor_radio`, `keeper_radio`...) | `radio_static` is a loop | a valve radio's dial swept through stations | wav |
| `kettle_whistle` | 17 acts | no kettle or whistle of that kind | a stovetop kettle coming to the boil | wav |
| `vinyl_crackle` | 16 acts (record players) | `sc_vinyl_crackle` is a lazy spacecraft pool, a loop | a needle set down, a few seconds of crackle | wav |
| `wheel_hum` | 13 acts (potter's wheel, pram, grinder, mangle, the hamster's wheel, lifts) | `freewheel` is a loop | a wheel spun up and slowing, one-shot | made |
| `music_box` | 12 acts (carousel, fortune machines, a cot mobile) | no music box. `station_chime` would sound like the metro | a wind-up music box, a phrase | wav |
| `pencil_scratch` | 11 acts | nothing like it | a pencil writing a line | wav |
| `bike_whirr` | 9 acts (exercise bike, bike pump, rental) | `freewheel` is a loop | an exercise bike pedalled a few turns | made |
| `waltz` | 9 acts (dances, `dnc_*`) | `rest_music` is a loop | a few bars of a waltz, a one-shot | made |
| `banya_ladle` | 7 acts (via `steam_hiss`: barber's towels and cologne, ovens, baking) | the banya's ladle is the right sound and stays as the data's stand-in | water on hot stones, a burst of steam | wav (Winter) |
| `sewing_rattle` | 7 acts | nothing like it | a sewing machine running a seam | wav |
| `tv_hiss` | 7 acts | `radio_static` is a loop | an old TV switched on, its hiss | made |
| `pan_sizzle` | 5 acts (`cooking`, `hall_cook_talk`...) and `ULyudKitchen` frying (repeated `PlayEffect`) | `rest_sizzle`, `wfair_sizzle` are loops | a few seconds of frying, a one-shot | none |
| `brush_strokes` | 5 acts (easels, glazing) | nothing like it | brush strokes on canvas | made (`acts_sounds.py`) |
| `chalk` | 5 acts (blackboards) | nothing like it | chalk writing, a tap at the end | wav |
| `choir_hum` | 5 acts | no voices | a small choir humming one chord | made (`nature_sounds.py`) |
| `pingpong_ball` | 5 acts | nothing light and hollow enough | a few table tennis hits | wav |
| `piano_chord` | 6 acts | no piano | one upright piano chord | made |
| `fridge_hum` | 4 acts (vaccine fridge, freezer, oven, espresso) | `vending_hum` is a loop | a compressor clicking on, one-shot | none (no prompt) |
| `washer_hum` | 4 acts | `vending_hum` is a loop | a washing machine churning a few seconds | made |
| `scissors` | 4 acts (haircut, fabric) | nothing like it | three snips | wav |
| `plane_wood` | 4 acts (workbenches, boats) | nothing like it | a hand plane's long shaving | made |
| `weights_clank` | 4 acts (barbells) | `hatch_close` is far too big | iron plates on a barbell set down | made |
| `footsteps_run` | 3 acts (track, gym) | the hero's steps are procedural, not a pool | a few running strides | made |
| `foosball_rattle` | 2 acts | nothing like it | table football rods and ball | made |
| `dance_square` | acts `pev_invite`, `pev_white` | `rest_music` is a loop | a promenade band's few bars | none |
| `tape_hiss` | acts `cap3_cassette`, `okafor_records` | `radio_static` is a loop | a cassette or reel tape starting | none |
| `gulls_feed` | acts `farlight_ledge`, `ship_gull_feed` | no gull pool (the birds' calls are per-species assets) | gulls squabbling over bread | wav (Ship) |
| `ship_engine` | acts `ship_engine_door`, `ship_engine_gauge` | nothing like a diesel room's roar | an engine room's roar | wav (Ship) |
| `ship_telegraph` | act `ship_telegraph` | a bell alone is not the telegraph | an engine-order telegraph's jangle and clank | wav (Ship) |
| `dryer_hum` | act `salon_dryer` | `lift_hum` is a loop | a hood dryer switched on | made |
| `fire_crackle` | act `t3_kiln` | `north_campfire` is a loop, and not imported | a kiln's fire, a one-shot | none |
| `birds_morning` | act `school_yard_feeder` | the birds' calls aren't soundscape pools | sparrows at a feeder | made |
| `leaves_rustle` | act `street_rake` | nothing like it | a rake through dry leaves | made |
| `file_rasp` | act `t4_vice` (not pooled) | nothing like it | a file on metal in a vice | none |
| `tools_clank` | act `t4_round` (not pooled) | nothing like it | hand tools knocked on a bench | none |
| `venik_swish` | `ULyudWinterPlay` the banya's venik, act `street_whitewash` (via `brush_stroke`) | the right sound, waiting | a birch venik's swish | wav (Winter) |
| `rod_swish` | `ULyudFishing` the cast | its stand-in `venik_swish` is not imported | a rod whipped through the air | none (prompt in sounds.json) |
| `steam_hiss` | `ULyudKitchen` the pot calling, a stewing recipe's sound | its stand-in `banya_ladle` is not imported | a burst of steam | none (prompt) |
| `ice_crack`, `ice_fall`, `skate_stroke`, `skate_stop`, `snow_scoop`, `snow_pat`, `snowball_throw`, `snowball_hit` | `ULyudWinterPlay` | nothing icy or snowy is imported | as named | wav (Winter) |
| `north_campfire`, `north_vent`, `north_spring`, `north_mudpot` | `ALyudCampfire`, `ALyudFumarole` (`AttachLoop`) | no fire, steam or mud loop is imported. A frying sizzle for a campfire would be a lie | as named | wav (North) |
| `bonfire_loop`, `drums_loop` | `ULyudFestivalSubsystem` (`LoadOrStandIn`, loops) | `bonfire_loop`'s stand-in `north_campfire` isn't imported, and nothing imported is a drum loop | a bonfire roaring; folk drums | wav (Festival) |
| `projector_whirr` | `ULyudCinema` (`AttachLoop`) and 4 acts | nothing like a projector | a 35 mm projector running, a loop | wav |
| `bees_hive`, `frogs_reed` | `Content/Audio/sound_points.json` only, which no C++ reads | nothing would play them anyway | as named | made |

Also not reachable by any alias: `ship_horn`, `ship_horn3`, `ship_hum`, `ship_wash`, `ship_rigging`, `ship_creak`,
`ship_chain` for the cruise itself (`ULyudCruiseScenery` and `ALyudMotorShip` load `/Game/Audio/Ship/S_<id>_01` with
`LoadObject`, not `Pick`), and `skate_glide` (`ULyudWinterPlay::Sound`, `LoadObject`). These play only once the Ship and
Winter groups are imported.

**The cheapest big win is the Mac import.** The `Diary`, `Ship`, `Winter`, `North` and `Festival` wavs and 12 `City`
ones are already committed, and importing them retires 11 of the stand-ins above with no data change. With
`IMPORT_ONLY=audio/sfx/<group>/`, run it for `diary`, `ship`, `winter`, `north`, `festival` and `city`.

## Content to fix (not aliases: the act or tone names a loop itself)

2026-12-23: all fixed (docs/audits/unconnected_i_1222.md); `silent_sounds_audit.py --strict` and
`tools/check_unconnected_sounds.py` now fail on any of them.

`silent_sounds_audit.py` now lists these under "interiors.json one-shots that are loops". Each one starts a loop that
nothing stops:

- `clock_tick` on 15 acts (`clinic_clock`, `cog_clock`, `farlight_bell_wind`...): `clock_tick` is a loop by design (the
  `clock_room` tone's loop; its stand-in `sail_stopwatch` is a loop as well). The acts want a one-shot of their own (a clock
  wound, or one tick) or no sound. The alias can't split the two uses.
- `projector_whirr` on acts `cinema`, `cinema_reel`, `cinema_week`, `san_film`: a loop (silent now, wrong once imported).
- `ship_creak` on 12 acts: a loop once imported. For now they play `sail_mast_creak`; they want `wood_creak`, a one-shot.
- `sail_hose` on act `sail_wash`, `vending_hum` on act `sp_p_pump`: loops named directly.
- Tone shots: `cat_purr` in `lighthouse_room`, `radio_static` (twice) in `lighthouse_storm`: tone shots are one-shots.
  `cat_meow` and `radio_pips` would do.

## Check by ear on the Mac

1. Before anything else, play an act that named a loop at `1659d118` (a porthole's `wind_soft`, a TV, the exercise bike) on a
   build of main. This tells whether a looping asset through `PlayEffect` really plays on (the reason for this change) or
   is refused. Either way the new build must not start one. The `clock_tick` acts are the ones still left to hear it on.
2. Open the diary and turn pages: `rest_menu` stands in for the page turns until the Diary group is imported. It should not
   be too loud at 0.8 or sound like a restaurant. Read a book on a shelf or peek into a mailbox (`diary_page`), and take an
   item from someone (`diary_take`).
3. The jukebox and the club hall's stage lights (`lift_start`), and a payphone's dial (`sail_block_run`).
4. Stroke a cat (`cat_meow` now, once per stroke), run a barber's or ship's tap (`rest_pour`), the school bell
   (`sail_bell_double`), and the promenade band (`sail_fanfare`, at 1.0 it may be too loud for "listen to the band").
5. The ship's saloon tone (`lift_hum` as `ship_hum`) and a flat's neighbour radio through the wall (`rest_music` at the
   `flat_radio` tone's volume).
6. The festival's drum phase is silent now, where it used to play the fanfare over and over. It plays once the Festival
   group is imported.

## After the Mac import (2026-12-22, evening)

integrate-1222 e11e73f1 imported the wavs that were committed and never imported: City (chalk, jukebox_click,
kettle_whistle, music_box, pencil_scratch, phone_dial, pingpong_ball, projector_whirr, radio_tune, scissors, sewing_rattle,
vinyl_crackle), Diary (the five), Festival (bells, bonfire_loop, cheer, crowd_loop, drums_loop, firecrackers, firework_boom,
firework_launch), North (campfire, mudpot, river, spring, vent), Rounds (door_bell, paper_land), Ship (eleven) and Winter
(banya_door, banya_ladle, ice, skates, snow, snowball, venik_swish).

How the stand-ins apply (checked in the code, so nothing is hidden): ULyudSoundscapeSubsystem::PickPool uses
Content/City/sound_alias.json only when the id's own pool has no sound (`!P || P->Sounds.Num() == 0`), LoadOrStandIn only
when the path's own asset doesn't load, and interiors.py's resolve_sounds/alias_sound only when the id is not playable
(an imported asset, or a wav in audio/sfx). So an alias never overrode an id that has its own asset: the lines for the
imported ids were dead, not masking. They are taken out anyway, so the table says only what still stands in:

- Content/City/sound_alias.json: 21 lines retired (banya_door, bells, bonfire_loop, cheer, crowd_loop, diary_close,
  diary_open, diary_page, diary_pages, diary_take, door_bell, firecrackers, firework_boom, firework_launch, jukebox_click,
  north_river, paper_land, phone_dial, ship_bell, ship_creak, ship_hum); 44 remain, all for ids still without an asset.
  None of the real sounds is the wrong kind for its caller: bonfire_loop, crowd_loop, north_river (LoadOrStandIn into a
  looping component), ship_hum and ship_creak (ALyudCruiseScenery Loop) are loops played as loops; the rest are one-shots
  played by PlayEffect or as one-shots.
- tools/city/content/talk.json sound_alias: no line hides a real sound (none of its keys has an asset); the round-2 targets
  that were wavs waiting for the import (snow_scoop for plane_wood, skate_stop for file_rasp, venik_swish for the brushes and
  leaves, banya_ladle for steam_hiss) now actually sound. Content/City/interiors.json regenerated: unchanged (interiors.py
  already counted the wavs as playable).
- Kitchen: the pot's boil-over (a step opening on a "steam_hiss" dish) now plays steam_hiss (its stand-in banya_ladle, a
  2.6 s one-shot, imported) instead of the cigarette's putout; the pan keeps cig_putout. The simmer every few seconds keeps
  swim_bubbles (the ladle's splash is too much that often).
- tools/city/silent_sounds_audit.py already reads the imported assets from `git ls-files` (LFS pointers count), so it needed
  no change: it now reports "0 now have a sound of their own".

Numbers now (silent_sounds_audit.py): 277 ids referenced; ok 143, alias 70, lazy 46, missing 15, unpooled 3; silent 18
(bees_hive bike_whirr birds_morning choir_hum dance_square dryer_hum fire_crackle footsteps_run fridge_hum frogs_reed
pan_sizzle piano_chord tape_hiss tv_hiss waltz washer_hum wheel_hum wind_soft). --strict: 0 stand-ins of the wrong kind,
0 with no imported asset, 0 interiors.json one-shots that are loops. Still no asset: MU_festival_1/2 (stand-in rest_music).

Must be heard in the engine: open and shut the diary (Tab), turn a page (its own diary sounds, not the menu's paper);
the winter banya door; a festival evening (cheer, bells, the bonfire's crackle loop, fireworks); the north river near the
water; aboard the motor ship (hum and creak loops); the paper round's door bell and a paper landing; cook ukha at a stove
and let a step open (the ladle's hiss, not too loud at 0.55).
