# Yacht school (яхтенная школа)

Dima's ask (2026-11-27): a sailing school where schoolchildren and adults train on small training dinghies (the Soviet
«Луч» and the like): sail physics on the game's real wind, a helm the player works, lessons, races, animations, a daily
timetable. It opens in spring when it is warm (late April / May) and closes in November.

This file is the **contract** between the parts while they are written in parallel; each part's owner replaces its
section with the real description when done. Branch `yacht-school`.

## The school

- **ДЮСШ парусного спорта «Луч»** (children's and youth sailing school "Luch"; ja ヨット学校「ルーチ」). A boathouse
  (эллинг) on the beach by the SOUTH side of the pier's root (the banya is on the north side), a boat park with dinghies
  on launching trolleys, a slip of boards over the sand, a signal mast with flags, a windsock, a coach's launch.
- **Boat classes** (ids are fixed, used in code, data, mesh names):

  | id | Boat | Crew | LOA | Beam | Sail | Hull |
  |---|---|---|---|---|---|---|
  | `optimist` | «Оптимист», the children's pram, sprit sail | 1 child 7-12 | 2.30 m | 1.13 m | 3.3 m² | 35 kg |
  | `cadet` | «Кадет», two children, mainsail + jib | 2, ages 10-16 | 3.22 m | 1.27 m | 5.2 m² | 54 kg |
  | `luch` | «Луч», the single-hander (teens, adults, the hero) | 1 | 4.23 m | 1.37 m | 7.06 m² | 59 kg |

  The coach's launch `launch` is an aluminium motor boat («Казанка»-like, 4.6 m); race marks are orange inflatable
  cylinders `mark`; the start line is the launch (with a flag staff) and a pin buoy `pin`.
- **Season**: opening day = the first Saturday on or after April 25 (opening regatta and parade of sail, festival id
  `sail_opening`); closing = the first Sunday of November (closing regatta `sail_closing`, then the boats are laid up).
  Out of season the boats stand in the boathouse under covers, the coach is in on some days (theory, knots, repairs).
- **A day's go / no-go** (the signal mast shows it): daylight; mean wind 1.5-8 m/s for `optimist`, to 10 for `cadet`,
  to 12 for `luch`; no thunderstorm, no dense fog; sea ice gone. Too much wind = shore lesson (knots, theory at the
  blackboard, rigging on the grass). Tide: boats are rolled on their trolleys to the water's edge wherever the tide has
  it; sailing needs 0.5 m of water (centreboard half up under 1.0 m).
- **Groups** (real townsfolk; ids fixed): `kids` (optimists, ages 7-11), `juniors` (cadets and luches, 12-17),
  `adults` (luches, 18+), each with a coach; `race` = everyone on race days.

## Parts and owners

| Part | Files (only the owner edits them) |
|---|---|
| A. Sail physics, helmsman autopilot | `Source/Lyudmilovsk/Private/Sailing/SailModel.{h,cpp}`, `tools/sailsim/` |
| B. School rules: season, timetable, lessons, races, scoring, save; generator and data | `Private/Sailing/SailSchoolModel.{h,cpp}`, `tools/sailschoolsim/`, `tools/sailing/` (content.json, sailing.py), `Content/City/sailing.json` |
| C. Meshes | `blender/sailing/`, `unreal/scripts/import_sailing.py`, previews |
| D. Body clips and props | `blender/humans/` additions for sailing, `docs/yacht_school.md` "Clips" |
| E. Engine | `Public/Sailing/*.h`, `Private/Sailing/Lyud*.cpp` |
| F. People | activities, spots, members (idempotent add-on, never reroll the town) |
| G. Words, quests, stamps, items, shop, paper/radio, festival, dev mode, sounds | data + `tools/sailing/strings*.json` |

Rules for every part: plain-C++ models have NO Unreal types (namespace `LyudSail`), build with
`-Wall -Wextra -Wshadow -Wunreachable-code-loop-increment -Werror` under clang, are deterministic, and have a host test
`tools/<sim>/run.sh` (pattern: tools/kitesim, tools/winterplaysim). Frame: Unreal world, metres in the models, north =
+Y, the sea lies toward +X from the town's coast (compass: east = -X). The wind comes ONLY from
`LyudWeather::Regime/GustAt/HeightFactor` (model) / `ULyudWindSubsystem::GetWindAt(Location, HeightM, bOverWater=true)`
(engine): another thread is upgrading the wind tonight behind those calls, never edit Weather/ files. Waves and depth
from `ALyudSea::SampleSurface / DepthAt / SeaLevel`. Perf rules: docs/benchmark.md and the checklist (no per-frame mesh
rebuilds, moving meshes out of Lumen, pooled, nothing ticking far from the hero or out of season). Text: the
localization skill (ru/en/ja). Items: game-items skill. Dev mode: dev-mode skill.

## Shared names

- Namespace `LyudSail`; boat class enum `EBoat { Optimist, Cadet, Luch }`, ids as above.
- Engine: `ULyudSailing` (world subsystem, `Public/Sailing/LyudSailing.h`), `ALyudDinghy` (`Public/Sailing/LyudDinghy.h`),
  save object `ULyudSailingBook` ("Sailing"). Console `lyud.Sail.*`, dev group `sailing`.
- People conditions set by the engine (`UPeopleLifeSubsystem::SetCondition`): `sail_kids`, `sail_juniors`,
  `sail_adults`, `sail_race`, `sail_shore` (a shore lesson instead), `sail_season`.
- Place kind `sail_school`, plan-like ids `S-SAIL-SCHOOL` (boathouse), `S-SAIL-PARK` (boat park), `S-SAIL-SLIP`.
- Strings table `Content/Localization/sailing/strings_{ru,en,ja}.json`, keys `sail.*`; HUD/prompt keys `ui.sail.*`.
- Stamps collection `sailing`, quest ids `sail_*`, quest event `sail <what>`.
- Items: `sail_gloves`, `life_jacket` (worn), `sail_card` (the school's membership book), `knot_cord`.
- Meshes `/Game/Sailing/SM_Sail_<Name>`; sounds group `Sailing`, `audio/sfx/sailing/`.

## On the Mac: the order of things (nothing here has been compiled or seen in the engine yet)

Everything in this branch was written and host-tested in the cloud (2026-11-27/28). The engine code (`Private/Sailing/Lyud*.cpp`,
about 9,000 lines, plus small edits in People, City, Music, Festival and Inventory code) has never met a compiler; two audit
passes with stub headers found no compile errors, so expect a handful, not hundreds. Each part's own section has the details;
this is the order.

1. Build through `tools/wait_ubt_queue.sh`; fix the first-compile errors (the audits' watch lists are in "Engine: the boats"
   and "Engine: the school"). The game runs without any imported asset: code-built stand-in boats, shed, marks and flags.
2. `python3 tools/sailing/sailing.py --built` with `Saved/World/terrain_out.bin` (the real sea bed for the launch line and the
   areas), then `python3 tools/sailing/sailing_people.py`, `python3 tools/city/interiors.py`, `bash tools/sailschoolsim/run.sh`.
3. Meshes: `unreal/scripts/import_sailing.sh` (builds the GLBs with Blender, makes the materials, imports to `/Game/Sailing`);
   signs: `python3 tools/make_sailing_signs.py`. Commit the finished assets to LFS.
4. Clips and props: the six steps of "Clips (part D) / Mac steps" (bake on Guy_a, look at the sheets, retarget, import; props).
5. Sounds: `python3 tools/sailing/sounds.py && python3 tools/sailing/sounds.py --check`, then `IMPORT_ONLY=sfx/sailing` with
   `unreal/scripts/import_audio.py`; commit the wavs to LFS.
6. Icons: `python3 tools/sailing/icons.py` (the Higgsfield grid is pinned in `tools/sailing/icon_grids.json`), look at every
   cell, then the game-items skill's import.
7. Look, offscreen first: F7, group `sailing`. `lyud.Sail.Season 1`, `lyud.Sail.Fleet 22`, `lyud.Sail.Board luch`,
   `lyud.Sail.Lesson first_sail`, `lyud.Sail.Race`, `lyud.Sail.Capsize`; a kids' session in July at 15:00, a Wednesday race,
   the winter lay-up. Things nobody has seen and that were guessed: prop rotations and door swing in the boathouse, the crew's
   seat positions, the hero's seat lag, the cadet's board swing, key clashes at the helm (E/Q lean, Z/X board, Left Alt bail).
8. Bench against main with the fleet afloat (`lyud.Sail.Fleet 22`) and with `lyud.Sail 0`, alone, per docs/benchmark.md.

Known and left: NPCs run dead downwind: the polars put a dead run within 3 % of the best downwind VMG for all three classes
in every wind, so `RunAngle` is 180 and `Heading()` mode 2 (gybing down the angles, its side sign checked) never starts; the
people's walk grid does not know the boathouse;
the fleet still samples `GetWindAt` per boat (main now has batched `GetWindsAt`); 133 spoken lines are unvoiced; the wind thread's new calls (shifts, gust fronts, batched queries) are not used yet.

## First run in the engine (2026-12-11)

Built and run offscreen on the Mac (shots in `Saved/EngineCheck/sail*`, not committed). Seen working: the site (the
boathouse, the park, the slip to the water, the sign, the flags, the roof's sock), a children's morning in July through
gather, rig, launch and the water with the clips and the jackets, the coach's launch with its driver, a race day held
ashore at low water, the winter lay-up under snow, the hero aboard the Luch with her HUD, the first lesson's lines,
the race's course, a capsize with the hero in the water by the board.

What the run taught:

- `lyud.Sail.Fleet 22` only counts at the next going-out, and the boats are pushed off the slip one by one: the fleet
  is all afloat some minutes later. Wait for it before measuring or shooting.
- The first lesson keeps the boat from going over (the assist): try `lyud.Sail.Capsize` outside the lesson.
- A race day by the calendar depends on the tide: at low water it is held ashore (`race shore: ashore (low_water)`).
- The town's wind system puts a windsock on the beach 12 m from the school's own: the site takes the town's one down
  (`TickSite`, once the wind's tell-tales are up).
- The rooms follow the hero's eye: with a free camera and the hero outdoors they come out black. Look at them with the
  hero standing inside. The rooms' lamps are on all through the school's hours (8 to 22: the rooms have small windows and were black by day
  in the engine); the lamps outside only when it is also dark.
- `Turned` (Blender's XYZ Euler into the site's frame) is right as written: Rz(-rz) Ry(ry) Rx(-rx).
- The wake's foam puffs were thick white ellipses: thinner and smaller now (`FoamPaint` opacity 0.2, `FWake::Tick`).
- At the helm the "in hand" hint is hidden with the hand taken.
- `Heading()` mode 1's sign was left as it is: the fleet tacks and reaches its marks in the engine.
- The fleet suite's `--built` bed is not committed (it needs the terrain of the machine).

## Sounds

All procedural and seeded (`tools/sailing/sounds.py`, numpy + scipy; nothing generated or paid for): 72 pools, 187
WAVs, ~10 min of sound, 48 kHz 16-bit mono, each with a `.json` sidecar (seed, parameters, levels, sha256, loop,
trigger, attenuation radius, priority). How they are made: cloth = trains of cloth snaps over a flutter of rustle bursts,
dacron crinkle and the sail's pressure thump; metal/wood/plastic = modal resonators (free-free tube partials for the
masts, bell partials as beating doublets, hull panel modes); water = hundreds of Minnaert bubbles over filtered noise
beds; the outboard = a two-stroke twin's firing train (two pops a turn) through an exhaust resonance, with the burble
out of the prop hub, piston rattle, gear whine and the idle's misfires. Loops are rendered on a circular buffer (events
wrap, slow curves periodic, FFT filters, whole numbers of cycles), then the seam is put where the level changes least.

- `python3 tools/sailing/sounds.py [words]` writes them to `audio/sfx/sailing/`; `--check` analyses every file (NaN,
  clipping, too quiet, DC, start/end clicks of one-shots, loop seams: the sample jump and the level step across the seam
  against the file's own onsets; prints peak, RMS, centroid and the low/high shares); `--table` prints the table below.
- **The WAVs are not committed from the cloud** (`*.wav` is LFS and the cloud can't push LFS objects): the branch has the
  script and the sidecars. On the Mac, regenerate them (deterministic; the sidecars' sha256 match with numpy 2.5.3 /
  scipy 1.18.1, another version may differ by a bit and that is fine), commit the WAVs to LFS, import.
- Mixing: `Private/Sailing/SailSound.h` (namespace `LyudSail::Sound`, plain C++, `tools/sailsoundsim/run.sh` checks it):
  - `FLoopMix MixLoops(const FTelemetry&)` - gain 0..1 and pitch 0.7..1.45 of the dinghy's nine loops (`ELoop`:
    luff light/mid/hard crossfaded by `FlogStrength` = luff x wind, leech, hull ghost -> chuckle -> plane, foil hum,
    cockpit slosh). `FTelemetry`: `SpeedMs` through the water, `Luff` 0..1, `HeelDeg`, `SheetLoad` 0..1, `bPlaning`,
    `WindMs`, `WaveM` (Hs round the boat), `WaterAboard` 0..1. `LoopPool(ELoop)` names the pool.
  - `unsigned StepEvents(FEventState&, const FTelemetry&, Dt, R1, R2, R3)` - the one-shots of this tick as `EEvent`
    bits (sail fill when the luff falls from a flog to drawing within 0.6 s, rope/mast creaks at most every 1.5 s, small
    clops / large slaps by speed and waves, spray with a large slap at speed in a breeze, rudder knock in a seaway);
    R1..R3 are the caller's seeded randoms; `EventPool(bit)`, `FillGain(wind)`, `SlapGain(T)`.
  - `FOutboardMix MixOutboard(rpm)` - the four engine loops (1000/1800/3000/4800 rpm) crossfaded at equal power only
    where both neighbours can be pitched (0.65..1.6) to the wanted rpm, so they meet in tune; `OutboardRpm()`.
  - `HalyardRate(wind)` - slaps a second of one parked boat's halyard (`sail_halyard_slap` one-shots, 0 under
    1.5 m/s, capped 6); `MixHalyards(wind)` - the light/fresh loops instead; `MixFlags(wind)` - the three small-flag
    loops, the windsock, their pitch.
  - Not covered by the header (the engine's own call): the gybe slam (boom angular speed), batten pop (a tack's luff
    peak), the capsize/sail-in-water/climb-in chain, the shore and the signals.
- The engine finds them through the soundscape's pools (`ULyudSoundscapeSubsystem::Pick("sail_...")`, group `Sailing`
  in `LyudSoundscape.cpp`'s list, up to 12 takes a pool); pool names all start with `sail_` because pool names are
  global. Masts: `sail_halyard_*_0N` are six masts at six pitches (372-694 Hz) - give each parked boat its own N, and the
  boat park far away one `sail_halyard_chorus_*` emitter (a dozen boats already mixed with distance).
- Import on the Mac:

  ```
  python3 tools/sailing/sounds.py && python3 tools/sailing/sounds.py --check
  IMPORT_ONLY=sfx/sailing UnrealEditor-Cmd unreal/Lyudmilovsk/Lyudmilovsk.uproject \
      -run=pythonscript -script=unreal/scripts/import_audio.py -unattended -nosplash
  git add audio/sfx/sailing/*.wav   # LFS; finished assets only
  ```

  -> `/Game/Audio/Sailing/S_<pool>_0N` (loops get `looping` from the sidecar); rebuild for the new pool names.
- Representative takes to listen to: `/mnt/project-files/yacht-school/sounds/` (the boat park's halyards, a hard flog,
  the chuckle, planing, a gybe, the bell, the outboard at 3000 rpm, a capsize).

| Pool (files) | s | Kind | Trigger | Radius m | Priority |
|---|---|---|---|---|---|
| **Sail** | | | | | |
| `sail_luff_light` (2) | 8.0 | loop | sail luffing a little (luff 0.15-0.5) or light air; gain/pitch from LyudSail::Sound::MixLoops | 25 | normal |
| `sail_luff_mid` (2) | 8.0 | loop | sail luffing in a moderate wind (head to wind, eased right out) | 40 | normal |
| `sail_luff_hard` (2) | 8.0 | loop | hard flogging in a blow (luff > 0.6 and wind > 7 m/s, or a capsized/head-to-wind boat in a gale) | 70 | high |
| `sail_fill` (4) | 1.3 | one-shot | the sail fills (luff drops from > 0.5 to < 0.2 within ~0.5 s): a whump | 35 | normal |
| `sail_gybe_slam` (4) | 2.0 | one-shot | a gybe, the boom slams across (boom angular speed past ~2 rad/s through the centreline) | 60 | high |
| `sail_leech` (1) | 4.0 | loop | leech flutter, a fast buzz of the sail's trailing edge, at speed (gain ~ speed, wind) | 15 | normal |
| `sail_batten_pop` (4) | 0.6 | one-shot | tacking, the battens pop through to the new side (after the luff peak of a tack) | 25 | normal |
| **Rigging** | | | | | |
| `sail_halyard_light` (6) | 16.0 | loop | loop per parked boat in light wind (2-5 m/s): a halyard tinking on its mast; 6 masts = 6 pitches | 35 | normal |
| `sail_halyard_fresh` (6) | 10.0 | loop | loop per parked boat in a fresh wind (> 5 m/s): halyards slapping fast; same 6 mast pitches | 45 | normal |
| `sail_halyard_slap` (6) | 2.4 | one-shot | one slap on a mast, for rate-driven play (LyudSail::Sound::HalyardRate(wind)); variant = mast pitch | 35 | normal |
| `sail_halyard_chorus_light` (1) | 20.0 | loop | loop at the boat park in light wind: a dozen boats' halyards (one emitter for the park) | 80 | low |
| `sail_halyard_chorus_fresh` (1) | 20.0 | loop | loop at the boat park in a fresh wind: a dozen boats' halyards slapping | 100 | low |
| `sail_block_click` (5) | 0.5 | one-shot | a pull on the mainsheet through the ratchet block (sheet shortened by ~0.2 m) | 12 | normal |
| `sail_block_run` (3) | 1.2-1.6 | one-shot | sheeting in hard hand over hand (a fast ratchet run) | 15 | normal |
| `sail_sheet_run` (3) | 1.5 | one-shot | the sheet runs out through the block (eased fast or let fly) | 15 | normal |
| `sail_cleat_snap` (4) | 0.4 | one-shot | a sheet or the vang snapped into a cam cleat (or flicked out) | 12 | normal |
| `sail_rope_creak` (4) | 0.7-1.3 | one-shot | a loaded sheet creaking on the block/fairlead (sheet load rising past ~0.7, ~1 per 3 s) | 10 | normal |
| `sail_mast_creak` (4) | 1.2-1.9 | one-shot | the mast groaning in its step under load (heel or gust peak, ~1 per 5 s) | 15 | normal |
| `sail_rudder_knock` (4) | 0.5 | one-shot | the rudder's pintles knocking in the gudgeons (a wave under the stern, a sharp helm) | 12 | normal |
| `sail_dagger_down` (3) | 1.0 | one-shot | the daggerboard slid down in its case until it seats | 15 | normal |
| `sail_dagger_up` (3) | 1.2 | one-shot | the daggerboard pulled up (shallow water, coming ashore) | 15 | normal |
| **Hull & water** | | | | | |
| `sail_hull_ghost` (1) | 8.0 | loop | ghosting, speed 0.2-1.2 m/s: water trickling and lapping at the bow | 12 | normal |
| `sail_hull_chuckle` (1) | 8.0 | loop | sailing at displacement speed 1-3 m/s: the bow wave chuckling | 20 | normal |
| `sail_hull_plane` (1) | 6.0 | loop | planing (speed > ~3.2 m/s, planing flag): hiss and roar under the hull | 40 | high |
| `sail_hull_hum` (1) | 4.0 | loop | planing fast, the foils humming (gain ~ speed past 3.5 m/s, pitch ~ speed / 4.5) | 10 | normal |
| `sail_wave_slap_small` (5) | 0.8 | one-shot | a small wave clops on the hull (at anchor, ashore in the shallows, ghosting) | 15 | normal |
| `sail_wave_slap_large` (4) | 1.6 | one-shot | the bow drops into a wave (pitching hard, upwind in a chop) | 35 | normal |
| `sail_spray` (4) | 1.5 | one-shot | a sheet of spray over the bow (wave slap large at speed > 2.5 m/s, wind > 6) | 20 | normal |
| `sail_cockpit_slosh` (1) | 6.0 | loop | water sloshing in a swamped cockpit (gain ~ water aboard) | 12 | normal |
| `sail_bail` (4) | 1.7 | one-shot | one scoop of the bailer: dipped, filled, thrown over the side | 15 | normal |
| `sail_capsize` (3) | 4.5 | one-shot | the boat capsizes (heel past ~70 deg): sail hits the water, crew falls in, the big splash | 80 | high |
| `sail_hit_water` (3) | 1.3 | one-shot | the sail slaps flat onto the water (a capsize to 90 deg, a dunked boom) | 40 | normal |
| `sail_climb_in` (3) | 3.0 | one-shot | a sailor climbing back aboard, dripping (after a righting, from a swim) | 15 | normal |
| `sail_ground_scrape` (3) | 1.8 | one-shot | the hull grounds on sand / runs up the beach (depth < board or hull draft while moving) | 20 | normal |
| `sail_bump_plastic` (4) | 0.7 | one-shot | hull bumps another boat or the trolley (GRP/plastic thud) | 20 | normal |
| `sail_bump_wood` (4) | 0.7 | one-shot | hull bumps the pontoon / the slip's boards (plywood thud) | 20 | normal |
| **Shore** | | | | | |
| `sail_trolley_boards` (1) | 6.0 | loop | a launching trolley rolled over the slip's boards (pitch ~ walking speed / 1.2 m/s) | 25 | normal |
| `sail_trolley_sand` (1) | 6.0 | loop | the trolley rolled over wet sand to the water's edge | 20 | normal |
| `sail_hull_drag` (3) | 1.6-2.0 | one-shot | a hull heaved a metre over the sand (no trolley; kids pulling an optimist up) | 20 | normal |
| `sail_hose` (1) | 6.0 | loop | a hose washing the salt off a hull at the boat park (after sailing) | 20 | normal |
| `sail_sail_roll` (3) | 2.5 | one-shot | a sail being rolled up / unrolled on the grass (dacron crackle) | 12 | normal |
| `sail_mast_step` (3) | 1.6 | one-shot | rigging: the mast dropped into its step (clunk, then the shrouds and halyard rattle) | 30 | normal |
| `sail_boathouse_open` (2) | 3.6 | one-shot | the boathouse's big sliding door rolled open (morning, before the first lesson) | 50 | normal |
| `sail_boathouse_close` (2) | 3.6 | one-shot | the boathouse door rolled shut with a bang (evening) | 60 | normal |
| `sail_buckle` (4) | 0.3 | one-shot | a life jacket's buckle clicked shut (putting on / taking off) | 6 | low |
| `sail_flag_squeak` (3) | 2.2 | one-shot | a signal flag hoisted on the signal mast (the pulley squeaking hand over hand) | 25 | normal |
| `sail_flag_light` (1) | 6.0 | loop | a small flag (signal mast, the launch's staff) in light wind 2-5 m/s | 15 | normal |
| `sail_flag_mid` (1) | 6.0 | loop | a small flag in a fresh wind 5-9 m/s | 20 | normal |
| `sail_flag_strong` (1) | 6.0 | loop | a small flag snapping in a strong wind > 9 m/s | 30 | normal |
| `sail_windsock` (1) | 8.0 | loop | the windsock rustling on its pole (gain ~ wind from 2 m/s) | 12 | low |
| **Signals** | | | | | |
| `sail_whistle_short` (3) | 1.4-1.5 | one-shot | the coach's whistle, one short blast (attention, 'go') | 150 | high |
| `sail_whistle_long` (2) | 2.4-2.7 | one-shot | one long blast (everybody, come in to the slip) | 150 | high |
| `sail_whistle_recall` (2) | 2.7-2.8 | one-shot | three blasts (recall / a boat in trouble) | 150 | high |
| `sail_horn_short` (2) | 3.0-3.1 | one-shot | start signal horn, short blast (the start, a minute signal) | 400 | high |
| `sail_horn_long` (2) | 4.4-4.8 | one-shot | start signal horn, long blast (the warning signal, finish of the first boat) | 400 | high |
| `sail_bell_single` (2) | 5.5 | one-shot | the school's bell by the boathouse, one stroke (half-hours of the timetable) | 200 | high |
| `sail_bell_double` (2) | 6.0 | one-shot | the bell, a double stroke ding-ding (lesson start/end, the hours in pairs) | 200 | high |
| `sail_megaphone_click` (3) | 0.5 | one-shot | the coach's megaphone keyed (before and after the words; the words are voice lines) | 40 | normal |
| `sail_megaphone_squeal` (2) | 1.3 | one-shot | megaphone feedback squeal (pointed the wrong way; comic beat) | 80 | normal |
| `sail_start_clap` (3) | 2.6 | one-shot | the starter's clap (a starting-pistol-like report) instead of the horn | 300 | high |
| `sail_stopwatch` (1) | 2.0 | loop | the coach's stopwatch ticking (5 beats/s) for the last 10 s of a start sequence (HUD) | 3 | low |
| **Launch** | | | | | |
| `sail_outboard_idle` (1) | 4.0 | loop | the coach's launch outboard («Вихрь»-like two-stroke twin) idling, ~1000 rpm | 60 | normal |
| `sail_outboard_low` (1) | 4.0 | loop | 1800 rpm (slow along the course); crossfade by pitch, see LyudSail::Sound::MixOutboard | 100 | normal |
| `sail_outboard_mid` (1) | 4.0 | loop | 3000 rpm (cruising to a mark) | 150 | normal |
| `sail_outboard_high` (1) | 4.0 | loop | 4800 rpm (flat out, planing to a capsized boat) | 200 | high |
| `sail_outboard_pull_fail` (3) | 1.8 | one-shot | a pull of the starter cord that doesn't catch (cold engine: 1-3 of these first) | 40 | normal |
| `sail_outboard_pull_catch` (2) | 3.5 | one-shot | a pull that catches: it sputters up to idle; crossfade into sail_outboard_idle at the end | 60 | normal |
| `sail_outboard_off` (2) | 2.4 | one-shot | the kill cord pulled at idle: the last coughs, the engine coasting down | 60 | normal |
| `sail_alu_slap` (4) | 1.2 | one-shot | the launch's aluminium hull banging on a wave at speed (rate ~ speed x chop) | 80 | normal |
| **Crowd** | | | | | |
| `sail_crowd_cheer` (2) | 5.0 | one-shot | the pier cheering a finish (claps building, a couple of whistles) | 120 | high |
| `sail_prize_claps` (3) | 4.5-5.5 | one-shot | polite applause at the prize-giving (a name read out, a cup handed over) | 60 | normal |
| `sail_fanfare` (2) | 3.6 | one-shot | a brass fanfare sting (regatta opening/closing, a cup awarded) — three trumpets | 150 | high |

## School rules and data (part B)

Single source: `tools/sailing/content.json` (written by hand). `python3 tools/sailing/sailing.py` places the school on the
terrace, lays the water areas and writes `Content/City/sailing.json` (the model's only input),
`Content/Dev/teleports/sailing.json` and `tools/sailing/strings_needed.json`; `--check` fails when a committed file is
stale or a footprint collides. The rules are `Private/Sailing/SailSchoolModel.h` (header only, plain C++17, namespace
`LyudSail`, no Unreal types; reads the JSON with `People/MiniJson.h`). Its names are prefixed `FSchool* / FRace* /
FLesson* / FSeason* / FTimetable*` and `School* / Race* / Season* / Lesson*` so they cannot meet part A's `SailModel`.
Boat classes are the ints `SchoolOptimist = 0, SchoolCadet = 1, SchoolLuch = 2` in `EBoat`'s order (a class set is a
bit per class, 7 = all). Tests: `tools/sailschoolsim/run.sh` (451 checks on the real data; `week Y M D` prints a week's
timetable, `season 2026` a resolved season's table; `scenario`: three years ticked as the engine ticks them, the wind
limits, the classes, race order, marks clear of the beach, the pier, the moorings and the bathers, the log saved before
each lesson).

Frame everywhere: Unreal world metres, +X to sea (compass west), +Y north. A wind is given as the vector it blows
**to**: `SchoolWindTo(fromCompassDeg)`. The frame is mirrored, so "left" of V is `(V.Y, -V.X)` and a mark left to port
is an anticlockwise turn on the map.

### Season

| | rule | 2026 | 2027 | 2028 |
|---|---|---|---|---|
| fitting out | the 14 days before the opening, 10-17 | Apr 11-24 | Apr 17-30 | Apr 15-28 |
| opening regatta | first Saturday on or after April 25 | Apr 25 | May 1 | Apr 29 |
| summer timetable | June 1 - August 31 | | | |
| children's Optimist regatta | June 1 | | | |
| Кубок Людмиловска | the weekend on or after June 20, two days | Jun 20-21 | Jun 26-27 | Jun 24-25 |
| closing regatta | first Sunday of November | Nov 1 | Nov 7 | Nov 5 |
| laying up | the 7 days after the closing | | | |

`ESeasonState { LaidUp, FitOut, Open, LayUp }`. Out of season the coach is in on Tuesday, Thursday and Saturday 15-18
(theory evenings: knots, rules). Sea ice closes the water whatever the date (`SeasonOpen(P, Date, bSeaIce)`).

### Go / no-go and the signal mast

Decided once at a session's start (`SchoolDecide`), not re-decided; afloat, `SchoolMustRecall` says when to bring them in.

| | optimist | cadet | luch |
|---|---|---|---|
| mean wind, m/s | 1.5 - 8 | 1.5 - 10 | 1.5 - 12 |
| gust keeps ashore over | 11 | 13 | 15 |
| recalled when the mean passes | 9.5 | 11.5 | 13.5 |

Also ashore: thunder, visibility under 400 m, dark (boats are ashore half an hour before sunset; lat 54.95, lon 20.3,
UTC+2, no summer time assumed), sea ice, low water (below). Storm: mean 14 or a gust of 19, the cone goes up. Luches reef
from 9 m/s (`FSchoolGo::bReef`). Low water: the trolleys are rolled over the flat to the first 0.5 m of water with no bar
shallower than 0.3 m beyond, at most 260 m from the slip's foot; the children's area needs 0.8 m, else the children are
towed out to the race area if the wind is under 6 m/s (`bTowOut`), else they stay ashore.

Mast states (`SchoolSignalAt`, flags top first, horn blasts on entering): `closed` (bare), `fitout` (flag_school),
`shore` (flag_school, flag_shore), `wait` (flag_school, flag_ap; 2), `sail` (flag_school + the class flags afloat:
flag_optimist / flag_cadet / flag_luch; 1; kept while a session that was decided to sail is on and not recalled, whatever
the wind has done since short of the recall), `race` (flag_school, flag_race + class flags; 1), `recall` (flag_school,
flag_recall; 3), `storm` (storm_cone). The coach launch's errand: `SchoolLaunchTask` (keep station; right a boat capsized
over 60 s, a child's over 20 s, children first; shepherd a boat more than 40 m out of the water's bounds; on a recall tow
the children home).

### Timetable

| | term (school days) | summer (Jun 1 - Aug 31) |
|---|---|---|
| kids (optimists, `coach_kids`) | Tue Thu 15:00-17:30, Sat 10:00-12:30 | Mon-Fri 10:00-12:30, Sat 10:00-12:30 |
| juniors (cadets + 3 luches, `coach_juniors`) | Wed Fri 15:00-17:45, Sat 13:00-16:00 | Mon-Fri 13:30-16:30, Sat 13:00-16:00 |
| adults (luches, `coach_head`) | Tue Thu 18:00-20:30, Sat 16:30-19:00 | Tue Thu 18:30-21:00, Sat 16:30-19:00 |
| Wednesday evening races (luch, 2 races, windward-leeward) | Wed 18:00-21:00 | the same |
| Sunday championship (all classes, 2 races, triangle) | Sun 11:00-15:00 | the same |

One launch, so no two sessions are afloat at once. A day off (the game's public holiday) has no lessons, only hire. The
opening, the closing, June 1 and the cup take the whole day (no lessons). A session whose time on the water does not fit
the daylight is held in the classroom (`Kind == "theory"`, `bDark`); a dark Wednesday race is simply not sailed.

A session's phases, each with a place key and an activity name for the people's part to map:

| kind | phases (minutes; `water` takes the rest) |
|---|---|
| lesson | gather 10 `changing` sail_change, rig 15 `rigging` sail_rig, launch 10 `slip_head` sail_launch, water `water:<area>` sail_drill, return 10 `slip_foot` sail_land, derig 15 `wash` sail_derig, debrief 10 `classroom_seat` sail_tea |
| shore (the decision was no-go) | gather 10 `changing`, shore `shore_pupil` sail_shore_lesson, debrief 15 `classroom_seat` |
| theory | gather 10 `boathouse_door` sail_arrive, theory `classroom_seat` sail_theory, debrief 15 `tea_table` |
| race | briefing 20 `notice_board` sail_briefing, rig 20, launch 15, water sail_race, return 15, derig 20, prizes 20 `podium` sail_prizes |
| recall (replaces the rest after the recall hour) | return 15, derig 15, shore `classroom_seat` sail_theory |
| fitout / layup | `paint_trestle` sail_paint / `boat_door` sail_layup |

The time on the water is cut into 2 drill blocks; `FSchoolNow::Drill` is one of `follow, triangle, tack_whistle,
figure8, capsize, starts, free` (by the group's list, the wind, the date; `capsize` only in water of 15 °C and wind
under 6), `Topic` on a shore lesson one of `knots, rigging, theory, rules`.

Open hire (a certificate holder, 50 a time, the boat `luch_9`): in season from 10:00 to an hour before sunset when
luches may sail, no regatta is on and no session has the luches out (`SchoolHireOpen`).

### Places

Boathouse, park and slip stand on the beach in the 25 m between the loungers and the pier, by the south side of the
pier's root, turned 4.5° with the shore. Terrace frame of `tools/city_plan.py` (s = metres inland from the high-water
line, y = map Y; UE y = map y + 7.9):

| id | what | s | map y | UE centre | size |
|---|---|---|---|---|---|
| `S-SAIL-SCHOOL` | boathouse; ridge points to sea; both doors in the north wall (boat door 3.2 m at s 16.1, people's door 1.1 m at s 21.0); classroom is the inland end s 18.2-23.5; wall 3.4 m, ridge 5.6 m, floor z -42.06 | 7.0 - 23.5 | 873.7 - 882.7 | (148.95, 886.65) | 16.5 x 9.0 |
| `S-SAIL-PARK` | fenced park (1.5 m), gate 3.4 m in the seaward side; an aisle along the boathouse wall, then three rows of trolleys | 8.5 - 23.5 | 882.7 - 896.5 | (149.10, 898.07) | 15.0 x 13.8 |
| `S-SAIL-SLIP` | plank slip from the gate into the water | 8.5 - -14.0 | 882.9 - 886.3 | head (156.18, 892.50), foot (178.61, 890.74) | 22.5 x 3.4 |

The contract's 20 x 15 m park does not fit between the loungers and the pier with the boathouse: it is 15 x 13.8 and holds
all 22 hulls (`school.park_slots`: 8 optimists in two ranks, 4 cadets, 9 luches, the launch on its trolley);
`school.hall_slots` are the same boats' winter places in the boathouse (optimists racked in tiers). The pier's deck edge
(map y 899) is 1.2 m clear of the fence. `sailing.py --check` proves no footprint overlaps a plot, stair, spot, prop,
collision box, the banya, the seawall or the pier; five soft slots of the people's data fall inside and are listed in
`school.displaced` for part F to move: `S-BEACH` sit_ground at (156.01, 883.9) and (153.46, 897.2), `S-TOWEL-07` (its spot
and both lie slots, about (155.7, 892.9)).

Place keys (`school.points`, each `pos` [x, y, z] in UE metres and `yaw`; a key with several slots has `slots`):
`entrance`, `gate`, `boathouse_door`, `boat_door`, `notice_board`, `bosun`, `wash` (3), `classroom`, `classroom_seat`
(12), `blackboard`, `tea_table`, `changing` (6), `rigging`, `signal_mast` (158.30, 895.14), `coach_mast`, `windsock`
(on the ridge), `coach_slip`, `slip_head`, `slip_foot`, `shore_lawn`, `shore_pupil` (8), `shore_boat`, `coach_shore`,
`knot_bench` (4), `paint_trestle` (3), `podium` (158.78, 896.21), `spectators_beach` (10, south of the boathouse),
`spectators_pier` (16, the pier's south railing at (240.9, 907.8)), `spectators_promenade`.

Dev teleports (`Content/Dev/teleports/sailing.json`): `sailing.school`, `sailing.park`, `sailing.slip`, `sailing.mast`,
`sailing.pier_view`.

### Water

Areas are polygons in `water.areas` following the shore (d = metres seaward of the high-water line):

| id | d | map y | min depth | for |
|---|---|---|---|---|
| `corridor` | -2 - 130 | 872 - 888 | 0.5 | out from the slip and home |
| `kids` | 90 - 370 | 700 - 876 | 0.8 | optimists, the hero's first lessons |
| `race` | 360 - 850 | 480 - 880 | 1.2 | cadets, luches, the regattas |

All lie south of the pier and keep clear (`water.keep_clear`, checked by the generator and the tests): 8 m off the
pier's deck and 28 m off its head, 6 m off the rowing boats' mooring line, 20 m off the winter ice hole, 300 m off the
railway's bank, 500 m off its island, 60 m off the beach (the bathers' strip; the corridor alone crosses it). Model:
`SchoolInside`, `SchoolEdgeDistance`, `SchoolNearestInside(Area, Pt, Margin)`, `SchoolInsideWater(P, Pt, &AreaId)`,
`SchoolNearestWater`, `SchoolAreaAfloat(P, Area, TideM)`.

Launch line: from (164.66, 891.83) along (0.997, -0.078). The bed along it is stored every 5 m (`water.launch.bed`).
**It is a guess from the macro relief** (`"bed_source": "macro"`): the trolleys reach water 16 m out at high water, 91 m
at -1 m, 167 m at neap low (-2 m), 246 m at -3 m; a little lower the haul from the slip's foot passes 260 m and nobody
launches; the
children's area is dry at spring low. In the engine use `SchoolLaunchPointSampled(P, DepthAt)` with `ALyudSea::DepthAt`
so the real bed decides; `SchoolLaunchPoint(P, TideM)` is the offline answer (`FSchoolLaunch::bGuess`).
`SchoolBoardDown(P, Depth)` is how far the centreboard can go down (all the way in 1 m of water, half in 0.5 m, up in less).

### Racing

Course (`RaceSetCourse(P, Kind, Class, WindTo, WindSpeed, Boats, Seed, TideM, AreaId = "", Laps = 0)`, the same for the
same `RaceSeed(Date, Event, Race, Class)`): square to the wind, inside the class's area with 15 m to spare and the
area's depth under every mark, shrunk and moved until it fits (`bOk` false: no race). Beat at 6 m/s: optimist 130 m,
cadet 220, luch 300, scaled 0.6 + 0.4 x wind / 6. `windward_leeward`: mark 1 to windward, a leeward mark by the line,
two beats. `triangle`: windward, wing (45° off, port side), leeward. `kids_triangle`: 70 m legs, two laps.
`figure8` (drill, no line): two buoys 50 m apart across the wind, rounded opposite ways. All marks to port. The line:
1.5 boat lengths a boat, at least 24 m, the launch at the starboard end.

Start (`RaceStartSequence`): -180 s the class flag and a horn, -60 s flag P and a long horn, 0 both down and a horn.
`FRaceTracker::Step(P, Course, T, Pos, HeadingDeg)` reads one boat's track (T from the gun) and returns events:
`Ocs` (over at the gun; `OcsCleared` when wholly back), `Started`, `Rounded`, `WrongSide` (must be unwound: a winding
count), `Missed`, `Touch` (within 1.1 m of a mark: one full turn inside 90 s, `PenaltyDone`, or DSQ at the finish),
`FinishRefused`, `Finished`, `Dns` (not started 240 s after the gun). `Close()` scores what is left (DNS, DNF, OCS).
More than half the fleet over: `RaceGeneralRecall`. Time limit for the first boat 25 / 30 / 35 min by class, 10 min
after it for the rest, 10 min between races.

Scoring: low point (`RaceScore`: place = points, ties share the mean; DNF, DNS, DSQ, OCS = entries + 1). Series
(`RaceSeriesTable`): 1 discard from 4 races, 2 from 9, 3 from 16; ties by the better scores, then the last race. Series
this season: `wednesday` (luch), `sunday` (each class, the championship; final tables in the news on the closing day),
`cup_lyudmilovsk` (2 days x 3 races, entry 20, the stamp for a podium), single days `sail_opening`, `sail_closing`,
`optimist_day`. Races nobody watches: `RaceResolve(P, Seed, Class, RaceEntries(P, Class), Wind, Gust, CourseLengthM)`
(skill + luck + a taste for wind; the better sailor wins more often, not always; more retire in a blow).

### The hero

Joining: a talk with the head coach, 150, the item `sail_card` (`SchoolCanJoin`, `SchoolJoin`). Lessons in order with
the duty coach, from 10:00 to 1.5 h before sunset on a season day when luches may sail, not during a regatta
(`LessonAvailable` gives the reason when not); `shore` any day the coach is in, also out of season.

| # | id | objectives (read by `FLessonRun::Step` from `FLessonTelemetry`) | wind |
|---|---|---|---|
| 0 | `shore` | 3 knots, the boat's parts, rig the boat (`Notify(P, "knot" / "parts" / "rig")`) | any |
| 1 | `first_sail` | follow the launch within 25 m for 90 s; hold a beam reach 60 s | 1.5 - 7 |
| 2 | `tacking` | hold close-hauled 45 s; 5 tacks without hanging in irons | 2 - 8 |
| 3 | `points` | 30 s each: close-hauled, beam reach, broad reach, run | 2 - 9 |
| 4 | `gybing` | 2 gybes without a capsize; 2 figure-eights | 2 - 8 |
| 5 | `capsize` | capsize and right the boat twice, each inside 90 s (warm water only) | 1.5 - 6 |
| 6 | `irons` | make sternway 3 s; stop within 4 m of the buoy | 2 - 8 |
| 7 | `mob` | pick up the buoy twice (within 1.8 m, under 1 m/s) | 2 - 9 |
| 8 | `landing` | a lap of the small triangle; land at the slip under 1.2 m/s | 2 - 9 |
| 9 | `racing` | start within 5 s of the gun; a windward-leeward lap (needs the certificate) | 2.5 - 10 |

Ranks: `none`, `yunga` (lesson 0), `helm3` (lessons 0-8: **the certificate**, hire alone and enter races), `helm2`
(lesson 9, 5 races, 20 miles), `helm1` (15 races, 60 miles, 3 podiums). The logbook `FSchoolLog` (member, lessons,
rank, races, wins, podiums, miles, hours, capsizes, the hire boat's wear, stamps, this season's series and the last race
day's tables) saves as one line of tokens: `Save()` / `Load()` (an empty log is `v1 0 -1 0 0 0 0 0 0 0 0 0 0 -1 -1 0 0 0
0`); a new year clears the series.

### Engine API (call order)

```
FSchoolParams P;  P.Load(JsonText, Error);                       // once
// every minute or so
SchoolConditionsAt(P, Date, Hour, bDayOff, bSeaIce, &States)     // -> sail_season, sail_kids, sail_juniors, sail_adults, sail_race, sail_shore (+ bFitOut)
SchoolSessionAt(P, Date, Hour, bDayOff, &States, &Weather)       // -> FSchoolNow: group, coach, phase, place key, activity, drill, area, race number
SchoolSignalAt(P, Date, Hour, Weather, bDayOff, &States)         // -> the mast's flags and horn
// at a session's start (FSchoolNow::Key changes): decide and remember
FSchoolGo Go = SchoolDecide(P, Date, Weather, Session.Classes);  // push FSchoolSessionState{Key, Go.Go, Go.Reason, -1}
// while afloat
SchoolMustRecall(P, Weather, Go, ClassRecall)                    // != None: set RecallHour in the state; SchoolNoteRecall(P, Log) if the hero was out
SchoolLaunchTask(P, Boats, LaunchPos, Station, bRecall, Home)    // the coach launch
SchoolLaunchPointSampled(P, DepthAt)                             // where the trolleys stop today
// a race in front of the player
RaceSetCourse(...); RaceStartSequence(P, Class); FRaceTracker per boat: Step(...) each tick, Close() at the time limit
RaceScore(Results); SchoolRecordRace(P, Log, Date, Event, Class, Results, Wind)
// at the end of a race day (or the next morning): everything not sailed in front of the player
SchoolResolveDay(P, Log, Date, Weather, WindTo, bDayOff, &Events)   // idempotent; returns SchoolNewsOfDay
// the hero
SchoolCanJoin / SchoolJoin; SchoolNextLesson; LessonAvailable; FLessonRun::Begin, SetCourse, Step; SchoolCompleteLesson
SchoolCanHire / SchoolHireOpen / SchoolHire; SchoolCanEnter; SchoolAddSailing(P, Log, Metres, Hours, Capsizes); SchoolMend
```

Every log-changing call returns `FSchoolEvents { Stamps, Quest, NewRank }`: give the stamps (collection `sailing`), fire
each quest event, announce the rank.

### Hooks for the other parts

- **Radio and paper**: `SchoolForecastForSailors(P, Date, Hours, bDayOff)` (the morning line: key `sail.radio.sail /
  reef / race / shore / storm / closed`, the reason, the best hour, the groups that will sail, today's regatta) and
  `SchoolNewsOfDay(P, Log, Yesterday)` (per class: key `sail.news.result / hero_won / hero_place / abandoned / opening /
  closing / cup`, the first three slots, the hero's place, the races, the wind; `bSeries` for a final table).
- **Spectators**: `SchoolSpectatorPull(P, Date, Hour, bDayOff, &Place)`: 0.25 Wednesday, 0.5 Sunday (`spectators_pier`),
  0.9 June 1 and the closing, 1.0 the cup, 1.2 the opening (`spectators_beach`), only while the boats are out.
- **Festivals**: the opening and the closing name the festival ids `sail_opening`, `sail_closing`, June 1 names
  `children_day`; the dates come from `SeasonOpening / SeasonClosing`.
- **People (F)**: groups `kids`, `juniors`, `adults`, `race`; staff slots `coach_head` (also the race officer),
  `coach_kids`, `coach_juniors`, `bosun`; sailor slots `kids_1..8` (optimists), `jun_c1..4` with crews `jun_x1..4`
  (cadets), `jun_l1..3` and `adult_1..5` (luches), each with a skill and a taste for wind in `fleet.sailors`; `person` is
  left for F to bind. Place keys and activity names are in the phase table above; the five displaced slots are in
  `school.displaced`.
- **Words (G)**: every key the rules and data name is in `tools/sailing/strings_needed.json` (275, each with a note):
  `sail.lesson.<id>.title / intro / obj<n> / hint<n> / done / fail`, `sail.tutor.*`, `sail.signal.*`, `sail.reason.*`,
  `sail.phase.*`, `sail.drill.*`, `sail.shore.*`, `sail.group.*`, `sail.rank.*`, `sail.boat.*`, `sail.staff.*`,
  `sail.sailor.*`, `sail.race.*`, `sail.status.*`, `sail.join.*`, `sail.hire.*`, `sail.radio.*`, `sail.news.*`,
  `ui.sail.*`, `city.coll.sailing*`, `festival.sail_*`, `dev.tp.sailing.*`. When `tools/sailing/strings.json` exists,
  `sailing.py --check` fails on a key it lacks.
- **Stamps** (collection `sailing`): `joined`, `first_sail`, `capsize`, `certificate`, `helm2`, `helm1`, `first_race`,
  `race_win`, `opening`, `closing`, `cup_lyudmilovsk`, `miles_10`, `miles_100`, `recall`.
- **Quest events**: `sail join`, `sail lesson <id>`, `sail rank <id>`, `sail certificate`, `sail hire`, `sail race`,
  `sail race_win`, `sail podium`, `sail cup <series>`, `sail capsize`, `sail recall`, `sail miles <n>`, `sail opening`,
  `sail closing`.
- **Items**: only `sail_card` is named by the rules (given on joining).

### To rerun on the Mac

The bed is the macro relief's. With the built terrain (`Saved/World/terrain_out.bin`):

```
python3 tools/sailing/sailing.py --built     # ground and bed heights from the built terrain; commit the result
tools/sailschoolsim/run.sh                   # the launch distances and the areas' depths are checked again
```

Then look at the school in the editor (`sailing.school`): the boathouse floor against the sand, the slip's foot against
the water at datum, the fence against the pier's piles; and check that the steamship's approach to the pier's head (not
known to this part) stays outside `water.areas`.

## Sail physics (part A)

`Private/Sailing/SailModel.{h,cpp}`, namespace `LyudSail`, plain C++17, no Unreal types, deterministic (its own
random numbers from `Seed`), no allocations in any step. Host test `tools/sailsim/run.sh` (rows `sailsim.quick`,
`sailsim.test` (slow, 1.5 min), `sailsim.polar` in `tools/run_all_suites.sh`).

### Frame and signs

World metres, north = +Y. `Yaw` is the Unreal yaw in RADIANS: forward = (cos, sin), starboard = (-sin, cos). Every
signed side value is + to starboard: `Heel`, `Boom`, `Jib`, `Hike`, `Rudder` (+ turns her to starboard when going
ahead), wind angles. True wind angle `Twa = WrapAngle(WindFromYaw - Yaw)`: + = wind over the starboard side =
starboard tack (the boom then lies to port, negative). Wind is a velocity (blows TOWARD), m/s. Speeds m/s, forces N,
angles rad, depth and wave height m.

### What is modelled

- **Boat**: 3 DOF on the water (surge, sway, yaw) + heel; pitch and wave roll are taken from the sea normal the caller
  passes. Inner step at most 1/60 s (up to 8 substeps a call, so a 4 fps frame is safe).
- **Sail**: apparent wind at the centre of effort; the boom swings toward the weathercock angle and is stopped by the
  sheet (`Sheet` 0 = hard in, 1 = right out; boom limit `BoomMin..BoomMax`). Soft sail: nothing under 8 degrees of
  attack (it flaps: `MainLuff` -> 1), full at 16, trimmed at 18, stalls past 21 into flat-plate drag. So she cannot
  sail closer than about 40-47 degrees, is fastest on a beam / broad reach, slower and rolly dead downwind. By the lee
  past 24 degrees the boom slams across by itself (`EvGybe | EvBoomSlam`, `BoomSlamSpeed` rad/s). The jib (cadet)
  follows the mainsheet unless `JibSheet >= 0`. In light air (under about 1.2 m/s over the sail) the cloth hangs.
- **Hull**: skin friction + a wave-making hump at Froude 0.4 + planing for the cadet and the Luch (`EvPlaningStart` /
  `EvPlaningEnd`, `Planing` 0..1), extra resistance in waves (more head-on), more astern. Centreboard and rudder are
  real foils (lift, induced drag, stall; work reversed when going astern): leeway 2.5-4.5 degrees close-hauled with
  the board down, several times more with it up (optimist 16). Rudder force goes with speed squared: none when
  stopped. Heel gives weather helm. A slow current can be passed in.
- **Heel**: sail heeling moment against form stability + crew weight (`Hike` -1..1 x `HikeArm`). Past 70 degrees she
  goes over (`EvCapsize`). On a run in a blow the sail drives a slow roll (death roll) that a good crew damps and a
  green one does not. Water comes aboard past `SwampHeel` and from a capsize; a swamped boat is slow and tender until
  bailed (`bBail`) or self-bailed at speed.
- **States** (`EState`): `Ashore`, `Moored` (does not move; sails flag), `Sailing`, `Swamped`, `Capsized` -> rarely
  `Turtled` (left alone, in deep water) -> `Righting` (hold `bRight`; 11-16 s by class, x(1.7 - skill), twice from
  turtled) -> `Swamped`/`Sailing`; `Aground` (depth < draught: lift the board, `EvFloatedOff`), `Towed`.
- **Depth**: draught = hull draught + board down x board length (0.82 / 0.94 / 1.00 m board fully down;
  0.12 / 0.14 / 0.15 m board up). `Draught(B)` tells it.

### Classes (tuning numbers; `Def(EBoat)`)

| | optimist | cadet | luch |
|---|---|---|---|
| Loa / Lwl / beam, m | 2.30 / 2.15 / 1.13 | 3.22 / 3.00 / 1.27 | 4.23 / 3.85 / 1.37 |
| main + jib, m2 | 3.3 | 3.9 + 1.3 | 7.06 |
| hull, default crew, kg | 35, 35 (one child) | 54, 90 (two) | 59, 75 |
| boom length, CE height, mast from midships, m | 2.00, 1.35, 0.62 | 1.95, 1.85, 0.35 | 2.75, 2.30, 0.85 |
| boom limits, degrees | 15..88 | 12..75 (jib 14..60) | 15..90 |
| board area m2 / length m, rudder area m2 | 0.22 / 0.70, 0.085 | 0.26 / 0.80, 0.10 | 0.33 / 0.85, 0.13 |
| planing share, hike arm m, swamps past | 0.30, 0.45, 30 deg | 0.75, 0.62, 32 deg | 1.00, 0.95, 28 deg |
| righting time (good crew), mast length m | 14 s, 2.35 | 16 s, 4.9 | 11 s, 6.1 |

`CrewMassFor(Class, AgeYears)` gives the crew's weight for an age (pass 0 to `Init` for the default). Shared sail
numbers: ClMax 1.35, CdA = 0.05 + 0.16 Cl^2, hull friction Cf 0.0045, rudder 45 degrees hard over, capsize at 70
degrees. Speeds from `tools/sailsim/run.sh polar` (wind AT SAIL HEIGHT, flat water, good crew): optimist 1.5 m/s in
3, 2.2 in 5, 2.5 in 6, 3.2-3.5 in 10; cadet about 3.9 on a reach in 10; Luch 1.85 in 3, 3.0 in 5.5 (displacement),
5.8 in 10 (planing); best beating angle 47 / 44 / 41 degrees; a tack takes 2-4 s and costs half the way (more in the
Luch), full speed again in 6-8 s.

### The API and the call order

At load (any thread, once; otherwise 0.1 s a class is paid on the first far step or helmsman call): `WarmPolars()`.

Per boat, once:

```cpp
LyudSail::FBoat B;  LyudSail::FHelm H;
Init(B, EBoat::Luch, CrewMassKg /*0 = default*/, CrewSkill01, Seed);
Place(B, X, Y, Yaw, EState::Ashore);          // or Moored; PlaceSailing(B, X, Y, Yaw, Speed) to start afloat
HelmInit(H, Skill01, Seed);                   // NPC boats only
B.Assist.bAutoSheet / bAutoHike / bNoCapsize  // the player's easy mode, any time
```

Per tick, near boats (the full model):

```cpp
FEnv E;                                   // at the boat
E.WindX, E.WindY   = GetWindAt(Location, 2.0 m, bOverWater = true) in m/s, world, blowing toward (gusts included)
E.Depth            = SeaLevel - bottom, m (ALyudSea::DepthAt); <= draught grounds her
E.NormalX/Y/Z      = ALyudSea::SampleSurface normal at the boat (unit; flat = 0,0,1)
E.WaveHs           = significant wave height there, m
E.CurrentX/Y       = optional slow current, m/s

FControls C;                              // the player: from the input; an NPC: C = HelmUpdate(H, B, In, Dt)
Step(B, C, E, Dt);
// then read B.Out (FOutputs) and B.Out.Events (bits valid for this step only)
```

`FControls`: `Rudder` -1..1, `Sheet` 0..1 (0 hard in), `JibSheet` (-1 = follow the main), `Hike` -1..1 (+ = crew to
starboard), `Board` 0..1 (1 down), `bRight` (hold to right a capsized boat), `bBail`. To launch from the beach:
`Place(..., EState::Sailing)` (or `PlaceSailing`) when the crew pushes off; to land: `Place(..., EState::Ashore)`.
To tow: `StepTowed(B, HitchX, HitchY, RopeLen, E, Dt)` instead of `Step` (state `Towed`).

`FOutputs` (all the engine draws and plays): `X, Y, Yaw, VX, VY, YawRate`; `Speed` (through the water, along the
keel, negative astern), `Sog`, `Leeway`; `Heel`, `Pitch` (wave + planing trim), `Boom`, `Jib` (signed angles from the
centreline), `MainLuff`, `JibLuff` (0 full .. 1 flapping), `CamberSide` (-1/+1 which way the cloth bellies, 0
flapping), `RudderAngle` (rad), `Board`, `Hike`, `Sheet`; `AppWindSpeed/Angle`, `TrueWindSpeed/Angle`; `Point`
(`EPoint`: InIrons, CloseHauled, CloseReach, BeamReach, BroadReach, Run), `bByTheLee`; `TellWindward`, `TellLeeward`
(`ETell`: Flowing, Lifting, Stalled) and `TrimError` (-1 sheet in .. +1 ease) for the telltales and the tutor;
`SheetLoad` (N) and `SheetLoad01`, `HelmLoad` (-1..1, the pull on the tiller); `Planing`, `Wake`, `Spray` (0..1),
`SlapStrength` (with `EvHullSlap`), `BoomSlamSpeed` (with `EvBoomSlam`), `Water` (0..1 aboard), `Righting` (0..1
progress), `State`. Events (`EEvent` bits in `B.Events` / `Out.Events`): `EvTack, EvGybe, EvCapsize, EvRighted,
EvGrounded, EvPlaningStart, EvPlaningEnd, EvHullSlap, EvBoomSlam, EvTurtle, EvSwamped, EvFloatedOff, EvLuff,
EvBailed`.

Helpers: `TrueWindAngle(Yaw, WindX, WindY)`, `WindFromYaw(WindX, WindY)`, `IdealSheet(B)` (the sheet that trims her
now), `Vmg(B, TargetX, TargetY)`, `PolarSpeed(Class, Twa, Tws)`, `PolarHeel`, `BeatAngle(Class, Tws)`,
`RunAngle(Class, Tws)`, `Advice(B, E)` -> `EAdvice { None, SheetIn, Ease, BearAway, InIrons, Hike, BoardUp,
BoardDown, ByTheLee, RightBoat, Bail, FloatOff }` (one hint, the most urgent; `AdviceName` gives a short id).

**NPC helmsman**. Fill `FHelmInput In` each tick: `WindX/Y` (the same as `E`), `Depth`, optional
`DepthFn(User, X, Y)` + `MinDepth` (default 0.6 m; it is called for a few points ahead 4 times a second) and/or
`Poly` (the allowed water: x,y pairs of a simple polygon), `Neighbours` (an array of `FNeighbour { X, Y, VX, VY,
Length, Tack }` within some 60 m: other dinghies with `Tack = Out.TrueWindAngle >= 0 ? +1 : -1`, and Tack = 0 for the
launch, marks, swimmers, capsized boats = always kept clear of). Orders by `HelmOrder(H, O)`:

- `EOrder::SailTo` (X, Y, Radius; `H.bArrived` when inside: give the next mark; `Lane` = how wide it beats),
- `EOrder::Station` (jogs to and fro across the wind within Radius of X, Y; `H.bOnStation`),
- `EOrder::Follow` (the duckling file: set `LeaderX/Y/Yaw/Speed` every tick by writing `H.Order` directly, `Slot` 1..N,
  `Gap` m; the launch should lead at 1.2-2 m/s: under 0.8 m/s a dinghy does not answer her helm; when the leader
  stops (under 0.5 m/s) the boats jog about places fanned out astern of it),
- `EOrder::Ashore` (sails to X, Y on the beach, lifts the board, `H.bArrived` on touching: then `Place(..., Ashore)`),
- `EOrder::Idle` (lies beam-on with the sheet flying).

`Skill` 0..1 and the seed give reaction time, how far they hike, overstanding, wobble, timidity. The helmsman tacks
on laylines and headers, wears round instead of gybing when green and it blows, gets out of irons by backing the
rudder (a beginner late), rights the boat after a capsize, bails, keeps clear by the rules (port gives way to
starboard, windward to leeward, overtaking keeps clear, anything slower than 0.6 m/s is an obstacle). `H.Maneuver`
(`EManeuver`), `H.Tacks`, `H.Gybes` are there for the commentary.

**Far boats (LOD)**: instead of `HelmUpdate` + `Step`:

```cpp
HelmFar(H, B, In, Dt);                              // may be called a few times a second with the summed Dt
StepFar(B, H.CourseYaw, H.SpeedScale, E, Dt);       // every tick (or every few ticks with the summed Dt)
```

`StepFar` moves her at the polar's speed (x(0.72 + 0.28 skill), less in waves and in a blow), turns at a boat's rate,
keeps heel / boom / luff / events believable, capsizes beginners now and then over 5.5 m/s, and costs a third of the
full step (0.3 us against 0.9 us with the helmsman). Switching either way needs no call: the next `Step` or `StepFar`
picks the state up without a jump in place or heading (speed within 30 % over the next 2 s). The polar is in the wind
at sail height: always pass the 2 m wind.

**The coach's launch**: `FLaunch L; StepLaunch(L, Throttle -1..1, Turn -1..1, E, Dt)`; outputs in the struct (`Heel`,
`Pitch`, `Planing`, `Wake`, `EngineLoad`). `LaunchDriveTo(L, TX, TY, Cruise m/s, Radius, OutThrottle, OutTurn)` is its
simple driver. `LaunchLength` 4.6 m, `LaunchTopSpeed` 10.5 m/s.

### Tests (`tools/sailsim/run.sh test`: 241 checks)

| group | what is checked |
|---|---|
| polar | no way inside 30 degrees; beating angle; fastest on a beam or broad reach; run slower than the reach; optimist about 2 m/s in 5 and no flying in 8; Luch 2.5-3.5 in 5.5, 5-7 planing in 10; cadet planes in 10 |
| tack, irons, gybe | leeway; tack 2-4 s, way lost, back to speed in 6-8 s; stuck in irons with the sheet in, sternway, out by the reversed tiller; boom slam on the gybe, by-the-lee flag first |
| heel | pinned and not hiking in a blow: over in seconds; handled: stays up; righting times by class and skill, from turtle longer, never turtle in 2 m of water; swamped is sluggish, bailing; no-capsize assist |
| water | leeway board up against down; grounding by draught and floating off with the board up; no rudder at rest; calm: drifts with the current, sails hang; planing; waves slow her; hull slaps; pitching |
| tutor, assists | the `EAdvice` hints; easy mode: 30 min of every point of sail in a gusty blow without a capsize |
| launch | top speed, hump, turning, stopping, astern, driving to a point, towing a dinghy |
| determinism | same seed = same run bit for bit; steps of 1/30, 1/60, 1/120 s give the same course time within 1 %; a 4 fps step is stable |
| courses | 8 wind directions x 3, 6, 9 m/s (mean at 10 m, the game's gust field) x 3 classes x windward-leeward and triangle: good crews (0.9) all finish with no capsize; green crews (0.2) all finish, slower in every case, capsize in the 9 m/s gusts and never in 3 |
| fleet | 12 boats off a start line at 4 and 7 m/s: at most one touch; station within 40 m for 3 min (3 classes x 3 winds); six optimists in file behind the launch |
| LOD | far / full time round a triangle within 15 % (9 cases); 44 switches: no jump in place or heading, speed within 35 % in the next 2 s |
| sessions | 2 hours on four 2027 days (about 3, 5, 7, 9 m/s in the calendar; real wave field): out in file, station, laps, home; everyone back on the beach, nobody outside the water polygon, at most 2 groundings, at most 6 touches |
| cost | a far step under half of a full one |

`run.sh polar` prints the tables; `run.sh sail luch 6 0.2 tri 200 0.3` traces one boat; `run.sh session 2027 9 26 15`
traces a session.

### Known limits

- The polar is built in flat water with a good crew; `StepFar` corrects for waves, skill and a blow by factors.
- `RunAngle` is 180 degrees for all three classes in every wind (gybing angles never pay by 3 %), so the helmsman
  runs dead downwind; no spinnaker.
- The jib is a second sail on the same model (no backing it to help a tack, no slot effect).
- A full-strength 9 m/s day is hard on crews under skill 0.5: nine capsizes a boat in two hours in the session
  check. The school rules should keep beginners ashore well under the contract's upper limits.
- Green optimists and cadets rarely capsize on the course checks; the green Luch does (2 a run in 9 m/s).
- Boats do not collide in the model: the engine resolves hull contact. In a crowded rounding of the windward mark
  the helmsmen still touch a few times in two hours.

## Meshes (part C)

Script-built in Blender (`blender/sailing/`, one command: `python3 blender/sailing/build_all.py`; on the Mac
`unreal/scripts/import_sailing.sh` builds and imports to `/Game/Sailing/SM_Sail_<Name>`). Details, the full part list
and pivots: `blender/sailing/README.md`.

- **Boat frame**: metres, origin at the static waterline amidships, **+X forward, +Y port**, +Z up; Unreal X = x,
  Y = -y (Unreal +Y = starboard), Z = z. Every part's origin is its pivot (`blender/sailing/sockets.json` → `parts`).
- **Dinghies** (`optimist`, `cadet`, `luch`): `SM_Sail_<Optimist|Cadet|Luch>_{Hull, Mast, Boom, Main, Rudder, Tiller,
  Ext, Board}` + `SM_Sail_Optimist_Sprit`, `SM_Sail_Cadet_Jib`; LOD1 inside each part; `SM_Sail_<C>_Far` = the whole
  boat < 300 triangles. Rigged LOD0: luch ≈ 5.9k, cadet ≈ 6.1k, optimist ≈ 4.8k triangles.
- **Sockets** (`sockets.json`, both sides): helm, hike, cadet crew / crew_hike / crew_low (pelvis, facing, feet under
  the strap), hiking straps, mainsheet block and hand, tiller / extension hand grips (in the part's frame), boom end,
  painter, trolley contact.
- **Custom primitive data** for the boat's parts: [0] camber −1..1, [1] luff flutter 0..1, [2] sail number 0..999,
  [3..5] hull tint (linear RGB). Masters: `unreal/scripts/make_sailing_materials.py` (M_Sail_Cloth, M_Sail_Hull,
  M_Sail_Flag, M_Sail_Windsock).
- **Gear**: trolleys (`SM_Sail_Trolley_<C>`, the boat's origin at manifest `boat_origin`), winter covers
  (`SM_Sail_Cover_<C>`), sail bag, spars rack, the coach's launch `SM_Sail_Launch` + `SM_Sail_Launch_Motor`,
  `SM_Sail_Mark`, `SM_Sail_Pin`, `SM_Sail_Buoy`, `SM_Sail_MOB`, `SM_Sail_AnchorBlock`, `SM_Sail_Rope`, `SM_Sail_Block`.
- **Sails**: cloth panels with stitched seams after the real layouts, tablings, corner patches, batten pockets, windows;
  the picture's alpha = light through the cloth (M_Sail_Cloth subsurface). Three cloth looks per sail, chosen per boat by
  the SL_Sail slot's material: `MI_SL_Sail_<C>_<Main|Jib>` (new), `…_Old`, `…_Patched` (manifest `cloth_variants`).
- **Boathouse** after part B's site (16.5 × 9 m, both doors in the north wall: boat door 3.2 m sliding (two painted
  steel `SM_Sail_Boathouse_DoorLeaf` on an overhead rail), people's door ALyudDoor 1.20 × 2.18 hole; classroom in
  the landward 5.3 m, then the hall, changing room + wet store with a sail loft at the seaward end; plinth to −0.85 for
  the 7 % sand slope), built as 60s–70s seaside modernism: exposed concrete portal frame, a mono-pitch roof rising to
  the sea (soffit 4.0 → 5.6) and oversailing it, a continuous clerestory band, a gridded glazed wall to the sea over
  the tessellated mosaic, the starter's balcony (loft level 2.8, door `balcony`) with an external stair on the south
  side; the hero's spot there is `spots` → `deck_view`. `SM_Sail_Boathouse` (collision exact), `_Glass`, ~50 `SM_Sail_Prop_*`, 10 signal flags
  `SM_Sail_Flag_<id>`, windsock, park slab + fence + gate, slip boards. Placement: `blender/sailing/boathouse_layout.json`
  (building frame: origin on the floor in the middle of the footprint, +X to the sea, −Y the north wall): props with
  rooms and `interactive` kinds, boats on racks / trolleys, doors for `place_doors.py`, sliding doors, lamps, rooms,
  people's spots, the outside kit, flag hoist points.
- **Signs**: `tools/make_sailing_signs.py` → `textures/localized/<lang>/sail_sign_{name,door}.png`, keys
  `sign.sail.school_name`, `sign.sail.door_line1`, `sign.sail.door_line2` (proposed texts in
  `blender/sailing/sign_strings.json` until part G puts them in the strings tables).
- Previews: `/mnt/project-files/yacht-school/`.
- **On the water (2026-12-23, look round 9)**: `M_Sail_Cloth` now also writes the cloth's **normal** from the same sums
  as its WPO (the belly's depth along the chord, the luffing wave, and a small tremble of the leech of a drawing sail):
  before, WPO moved the vertices but the normals stayed those of the flat sheet, so the belly and the ripples of a
  luffing sail were drawn flat. `M_Sail_Hull` gets the **water's touch** afloat (its origin within 60 cm of
  `MPC_LyudWeather.Tide.x`; the outside skin only, COLOR_0.R): a wet, glossier band under a lapping line 1..7 cm over
  the heeled boat's waterline (world z of the origin), a thin scum line, green-dark under the water; ashore nothing.
  The wake (`FWake`, the same 28 lace puffs) lays the **Kelvin wedge** near and moving (> 0.9 m/s): two quarter-wave
  arms peel off the widest part aft drifting outward at a third of the boat's speed, the bow's white feather (one side
  a gap, by turns), the stern trail as before (a new puff takes a free one or the one nearest its end, so the long
  trail is not cut). All ALU / a 28-loop per puff: no new texture, light, translucency or instance.
  HLSL check: `python3 tools/sailing/look_check.py` (compiles the nodes as C++, the normal against the WPO surface by
  finite differences, the wet factors afloat / ashore). Preview port: `build_all.py --only boats --previews DIR --shots afloat`
  (`blender/sailing/engine_look.py`).

## Clips (part D)

People's body clips for the school and the props in their hands, all procedural (poser.py IK on the clips' body Guy_a,
like the house's own clips), baked to `/Game/Characters/Humans/Anims/A_Human_Sail_*` by retarget_clips.py.

**Files.** `blender/humans/sail_clips.py` (entry, bake, `sail_grips.json`), `sail_core.py` (boat numbers, mirrored
posing, grips, checks), `sail_clips_boat.py` (afloat), `sail_clips_shore.py` (shore, class, coach), `sail_preview.py`
(contact sheets), `standin_rig.py` (a 56-bone SK_Human_Skeleton stand-in for checking in the cloud, never baked for the
game), `sail_grips.json` (generated: every clip's hand targets in UE cm and the boat numbers it was posed with). Props in
`blender/humans/props.py` (`SAIL_MAKERS`). Contact sheets (side, front, top at 5 moments, clay body, stand-in boat drawn
from the same numbers, the tiller/extension/sheets drawn from the clip's own hand targets):
`/mnt/project-files/yacht-school/clips/Sail_<Clip>.png`; the props and the jacket worn: `Sail_Props.png`.

**Boat numbers.** Part C's `blender/sailing/sockets.json` is read when present (`sail_core.boat_from_sockets`): seat,
strap, mainsheet block, tiller pivot and length, extension, boom, mast, crew station, beam, deck height. The clips were
checked against the sockets.json of `yacht-school-meshes` 7ee3d9bc. When the boats change, re-run the bake (Mac steps).

### Frames and origins

Clip space is the usual body space (UE: the mesh faces +Y, +X its left, +Z up; Blender: faces -Y). In place, root at 0.

| frame | origin of the clip | how the engine places the body |
|---|---|---|
| boat (`Sail_Helm` ... `Sail_Climb_In`) | on the boat's centreline abreast the helm's seat (`helm_port.pos.x`), on the floor (`helm_port.feet.z` less the ankle's 8 cm x the class's body scale). `sail_grips.json` `boats.<class>.origin_in_boat` = (x, 0, z) m in the boat frame | attach the body at `origin_in_boat` (boat frame; UE cm = (x, -y, z) x 100), facing the bow (mesh +Y = boat +X: actor yaw = boat yaw - 90, as for any human mesh) |
| capsized (`Sail_Swim_ToBoard`, `Sail_Right`) | where the centreboard leaves the hull, on the water's surface; the hull lies on its side toward the clip's -X, the board sticks out along +X | attach to the capsized hull at the board's root, clip +X along the board |
| shore | on the ground between the feet, like every life clip | the actor on the ground as usual |
| seat (`Sail_Knots_Sit`, `Sail_Listen_Class`) | under the house chair's seat centre (seat top 47 cm, pelvis UE (0, 1, 56.7)), as the Sit clips | as a seated life pose |
| seat (`Sail_Coach_Drive`) | under the launch's aft thwart's centre (thwart top 40 cm), the outboard's tiller behind on the right | attach to the launch's helm seat |

**Port / Stbd.** Every boat clip comes as `_Port` (the body on the port side deck, i.e. starboard tack: tiller in the
right hand, sheet in the left) and `_Stbd` (its mirror image, posed mirrored, not bone-flipped). `Sail_Tack_Port` and
`Sail_Gybe_Port` start as `Sail_Helm_Port` and end as `Sail_Helm_Stbd` (and the other way round).

**Children.** A child is the same skeleton at a smaller BodyScale S. The optimist (posed for S 0.74) and the cadet (0.86,
helm and crew) clips are posed for a grown-up in the boat scaled by 1/S, so a child of that S fits the real boat
exactly. For a child of another S' raise the attach point by `deck_z * (1 - S'/S)` (deck_z in `sail_grips.json`) so the
seat stays on the deck; the hands' targets come from the boat anyway (below). The luch clips are for a grown-up (S 1); a
teenager in a luch takes the same offset with S = 1.

### The clips

45 clips: 15 boat clips as Port/Stbd pairs (30), and 15 shore ones. 30 fps.

| clip | s | kind | when |
|---|---|---|---|
| `Sail_Helm_Port/Stbd` | 8.0 | loop | luch helm on the windward deck: tiller and sheet corrections, looks at the luff, ahead, over the shoulder. Hike 0 |
| `Sail_Hike_Half_Port/Stbd` | 8.0 | loop | hiking with bent knees, the seat on the gunwale's edge. Hike 0.5 |
| `Sail_Hike_Full_Port/Stbd` | 8.0 | loop | full hike, legs nearly straight under the strap, hips over the water. Hike 1 |
| `Sail_Cadet_Helm_Port/Stbd` | 8.0 | loop | cadet helm (a teenager), centre mainsheet |
| `Sail_Tack_Port/Stbd` | 2.2 | one-shot | tack facing forward: tiller away, duck under the boom, cross, sit, hands swapped behind the back |
| `Sail_Gybe_Port/Stbd` | 1.6 | one-shot | gybe: quicker, lower duck, the sheet hand grabs the falls and throws the boom over |
| `Sail_Lull_Port/Stbd` | 8.0 | loop | very light air: kneeling in the cockpit's middle, leaning to leeward |
| `Sail_Opti_Helm_Port/Stbd` | 7.0 | loop | optimist child on the side deck, the sheet from the boom's block |
| `Sail_Opti_Bail_Port/Stbd` | 4.0 | loop | optimist child kneeling, bailing (prop `bailer` in the right hand), the extension held low |
| `Sail_Crew_Jib_Port/Stbd` | 6.0 | loop | cadet crew on the windward side trimming the jib sheet |
| `Sail_Crew_Tack_Port/Stbd` | 2.4 | one-shot | cadet crew tacking: old sheet off, under the boom, the new side, the new sheet |
| `Sail_Capsize_Fall_Port/Stbd` | 1.5 | one-shot | the boat goes over to leeward, the helm falls in; ends treading water at clip (1.25, -0.1, -0.95) m (water -0.05). Play it while the hull rolls (the legs pass where the deck was) |
| `Sail_Swim_ToBoard_Port/Stbd` | 3.0 | one-shot | capsized frame: from treading water to standing on the centreboard, hands to the up gunwale; ends as `Sail_Right` |
| `Sail_Right_Port/Stbd` | 3.0 | loop | on the board, leaning back in pulses until the boat comes up |
| `Sail_Climb_In_Port/Stbd` | 3.2 | one-shot | from the water by the side: haul, chest over, a leg in, roll into the cockpit, kneel up; then cross-fade to `Sail_Helm` |
| `Sail_Rig_Mast` | 5.0 | loop | rigging: the sail's sleeve threaded up the stepped mast hand over hand (mast 0.36 m ahead) |
| `Sail_Rig_Knot` | 4.0 | loop | crouched at the boat on its trolley, tying off ~0.5 m up |
| `Sail_Trolley_Push` | 1.25 | loop | walk in place at 0.65 m/s pushing the trolley's bow bar (0.78 m up, 0.5 m ahead). Rate = speed / 0.65 |
| `Sail_Launch_Hold` | 6.0 | loop | thigh-deep (water 0.6 m) holding the boat head to wind by the bow |
| `Sail_Hose` | 6.0 | loop | rinsing the hull: the nozzle (prop `hose_nozzle`) in the right hand, the hose in the left |
| `Sail_Carry_Mast` | 1.1 | loop | walk in place at 1.0 m/s, the mast on the right shoulder. Rate = speed / 1.0 |
| `Sail_Knots_Sit` | 6.0 | loop | the class at desks tying a knot (prop `knot_cord`, both hands) |
| `Sail_Listen_Class` | 10.0 | loop | the class at desks listening, following the board (3.5 m ahead), a nod |
| `Sail_Coach_Point` | 6.0 | loop | the coach pointing with the right arm out to sea / at the board |
| `Sail_Coach_Megaphone` | 5.0 | loop | the coach calling through the megaphone (prop `megaphone`, right hand), the left hand on the hip |
| `Sail_Coach_Drive` | 8.0 | loop | the coach on the launch's thwart steering the outboard behind on the right, looking round the fleet |
| `Sail_Whistle` | 3.0 | loop | the coach's whistle (prop `whistle`, right hand), the left arm up |
| `Sail_Flag_Hoist` | 2.4 | loop | a flag hoisted on the signal mast's halyard (0.33 m ahead), hand over hand |
| `Sail_Watch_Sea` | 8.0 | loop | a hand shading the eyes, the sea scanned slowly |
| `Sail_Cheer` | 3.0 | loop | the finish: fists up, a bounce, clapping |

Not made (TODO): a full-hike clip for the cadet's crew (Crew_Jib hikes moderately), the hero's first-person hands, a
wave from the boat at the parade of sail (the `wave` manner's gesture over `Sail_Helm` will do).

### Props

`/Game/Characters/Humans/Props/SM_Prop_<name>` (props.py; `EProp` names in `PeopleManners.h`, `HoldOf` in BodyGestures):

| prop | hold | notes |
|---|---|---|
| `megaphone` | Palm | the grip across the fist, the cone along the fingers |
| `whistle` | Fingers | chromed, the lanyard hanging from its ring |
| `bailer` | Palm | the optimist's scoop cut from a bottle |
| `knot_cord` | TwoHands | ~0.4 m of braided cord between the hands |
| `hose_nozzle` | Pointing | a brass pistol nozzle, the hose going back and down |
| `stopwatch` | Palm | the face out of the palm, the crown along the fingers |
| `start_flag` | Upright | a blue flag with a white square on a 0.74 m stick |
| `clipboard` | Palm | the race sheet |
| `life_jacket` | worn | below |

**The life jacket** (orange foam blocks on a cloth vest, a collar roll, white ties; Soviet style). Its origin is the
`spine_03` joint of a grown-up (Guy_a's size) and it is modelled in the body's rest frame (mesh space). Attach a static
mesh component to the body's skeletal mesh at bone `spine_03` with relative location 0, relative rotation
`RefPoseComponentSpace(spine_03).GetRotation().Inverse()` (so the jacket keeps the mesh's rest orientation over the
bone) and relative scale `BodyScale` (ANpcBody's; the hero's 1): a child's mesh is the same skeleton made smaller, not a
scaled component. One mesh fits every size that way (`Sail_Props.png` shows it on a grown-up and on a 0.74 child).

### How the engine plays them

- **Load and play.** `LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Characters/Humans/Anims/A_Human_Sail_Helm_Port.A_Human_Sail_Helm_Port"))`,
  then on the body's `ULyudBodyAnimInstance` (People/LyudBodyAnim.h): `PlayClip(Seq, bLoop, Rate, BlendTime, StartTime)`.
  One clip plays at a time with a cross-fade (0.3 s by default). While a resident is in a boat the life must not drive
  their body (ANpcBody picks a pose clip on its updates, and its `Play`/`Clip` are private): hand the body over to the
  sailing code, or play after ANpcBody's update. Call `SetOnFeet(false)` in the boat (no ground planting).
- **The hike** has no blendspace: `Sail_Helm` (0), `Sail_Hike_Half` (0.5) and `Sail_Hike_Full` (1) share one 8 s loop
  phase, so cross-fade between them keeping the phase: `PlayClip(Next, true, 1.f, 0.6f, CurrentClipPhase() * 8.f)`.
  Pick the nearest of the three to the autopilot's hike value; the hand IK below follows the real tiller and sheet.
- **The hands** (tiller extension, mainsheet, jib sheet): every frame `ULyudBodyAnimInstance::SetBikeRider(FBikeRiderPose)`
  (Public/Bikes/LyudBikeRider.h) with `Weight = 1`, `PelvisWeight = 0`, `TorsoPitch = 0`, `bAutoLean = false`,
  `HeadUp = 0`, both `Feet[i].Weight = 0`, and for each hand `Hands[i] = { Grip, Axis, Radius, PalmNormal, FingerDir,
  Weight = 1, Close = 1 }` (0 left, 1 right) in the mesh's component space (cm). LyudBikeRider::ApplyArms bends the arm
  by two-bone IK, turns the hand onto the bar and closes the fingers round it. The tiller hand: Grip on the extension at
  the dagger grip (part C's `hand_tiller_ext`; the cadet's `hand_tiller`), Axis along the extension, Radius 1.2 cm. The
  sheet hand: on the sheet (Radius 0.5) between its block and the clip's hand. `sail_grips.json`
  `clips.<Clip>.hands.<role>` holds each role's `hand` (l/r), `grip_cm`, `axis`, `palm`, `fingers` and `radius_cm` at the
  clip's first frame (UE, clip space): the rest values, and a check of the IK. Ease Weight to 0 for the hand swaps in
  `Sail_Tack`/`Sail_Gybe`/`Sail_Crew_Tack` (the clip carries the hands across) and for the capsize set.
- **The hero** runs HeroAnimInstance, which cannot play arbitrary clips: in the boat give the hero's mesh a
  ULyudBodyAnimInstance (same skeleton) while sailing, or add a clip slot to HeroAnimInstance (part E).
- **Manners** (residents at the school; PeopleManners): `sail_rig`, `sail_knot`, `sail_hose`, `sail_knots` (seated),
  `sail_listen` (seated), `sail_point`, `sail_megaphone`, `sail_whistle`, `sail_flag`, `sail_watch`, `sail_cheer`: rows in
  `Content/PeopleData/manners.json` at place kind `sail_school`. Each plays its own clip through `LyudGesture::ClipFor`
  (standing, or seated where `LyudGesture::ClipSeated`), its prop in the right hand. Part F may narrow the rows to its
  activities (`doing`).

### Mac steps

```sh
# 1. pose and bake the clips on Guy_a (reads blender/sailing/sockets.json; writes Saved/ClipSources/sail_clips.glb,
#    blender/humans/sail_grips.json, Saved/ClipSources/sail_clips_report.json); add -- --preview DIR for sheets
Blender -b -P blender/humans/sail_clips.py
# 2. carry them onto the clips' body (clips.json source "sail"); no --only = every clip
Blender -b -P blender/humans/retarget_clips.py -- --only <the list below>
# 3. import Saved/LifeAnims/life_anims.glb (now only these) as /Game/Characters/Humans/Anims/A_Human_Sail_*
#    (LIFE_ONLY=<Name> only when step 2 made a single clip)
UnrealEditor-Cmd unreal/Lyudmilovsk/Lyudmilovsk.uproject -run=pythonscript -script=unreal/scripts/import_life_anims.py -unattended -nullrhi
# 4. the props
Blender -b -P blender/humans/props.py -- --only megaphone,whistle,bailer,knot_cord,hose_nozzle,stopwatch,start_flag,clipboard,life_jacket
unreal/scripts/import_props.sh megaphone whistle bailer knot_cord hose_nozzle stopwatch start_flag clipboard life_jacket
```

The list: `Sail_Helm_Port,Sail_Helm_Stbd,Sail_Hike_Half_Port,Sail_Hike_Half_Stbd,Sail_Hike_Full_Port,Sail_Hike_Full_Stbd,Sail_Cadet_Helm_Port,Sail_Cadet_Helm_Stbd,Sail_Tack_Port,Sail_Tack_Stbd,Sail_Gybe_Port,Sail_Gybe_Stbd,Sail_Lull_Port,Sail_Lull_Stbd,Sail_Opti_Helm_Port,Sail_Opti_Helm_Stbd,Sail_Opti_Bail_Port,Sail_Opti_Bail_Stbd,Sail_Crew_Jib_Port,Sail_Crew_Jib_Stbd,Sail_Crew_Tack_Port,Sail_Crew_Tack_Stbd,Sail_Capsize_Fall_Port,Sail_Capsize_Fall_Stbd,Sail_Swim_ToBoard_Port,Sail_Swim_ToBoard_Stbd,Sail_Right_Port,Sail_Right_Stbd,Sail_Climb_In_Port,Sail_Climb_In_Stbd,Sail_Rig_Mast,Sail_Rig_Knot,Sail_Trolley_Push,Sail_Launch_Hold,Sail_Hose,Sail_Carry_Mast,Sail_Knots_Sit,Sail_Listen_Class,Sail_Coach_Point,Sail_Coach_Megaphone,Sail_Coach_Drive,Sail_Whistle,Sail_Flag_Hoist,Sail_Watch_Sea,Sail_Cheer`.

Checked in the cloud on the stand-in only: before importing, look over the Mac bake's own sheets (step 1 with
`--preview`), since Guy_a's proportions differ a little from the stand-in's. Known contacts the checker reports (cm of a
limb's skin into the boat): thighs on the deck's edge 3-9 (hike, tack, the cadet's seats, the kneeling lull and
bailing), the capsize fall's legs where the deck was (the hull rolls away in the game), the climb-in's knees on the side
deck.

## People (part F)

Real townsfolk belong to the school and live its day. `tools/sailing/sailing_people.py` is an idempotent add-on: it never
rerolls the town. `tools/town/town_life.py` calls it last, after its other extras. Run it after `tools/sailing/sailing.py`.
`--check` fails when an output is stale, and `--table` prints the members table below.

It writes:
- `Content/PeopleData/sailing_members.json`: who belongs, and in which groups and roles.
- `Content/PeopleData/sailing_spots.json`: the places, and the record of the moved beach slots.
- Its 33 rows at the end of `activities.json`.
- The staff's occupations and duties in `townsfolk.json`.
- Their job titles in `Localization/town/strings_{ru,en,ja}.json`.
- The two moved `S-BEACH` slots in `town_places.json`.

The binding reaches `sailing.json` through one hook in `sailing.py` (`bind_people`). It runs after the doc strip. From
`sailing_members.json` it fills each `fleet.sailors[].person`, each `crew_person` and each `coaches.<slot>.person`. When
the binding changes, `sailing_people.py` reruns `sailing.py`. From the committed (pre-F) data its output is byte-identical
to what is committed, so the `gen.town_life` row stays green.

### Members

The picks are deterministic: a hash of the key, then filters.
- The age fits the group.
- The member is free at the school's hours. Their duties do not clash with the term timetable, the weekly regattas, the
  theory evenings or the fitting-out. The town's school is exempt in the summer weeks, because the life has no school
  holidays and the programme wins there.
- The session ends before their bedtime.
- Siblings get a small bonus, so `jun_x1` is `kids_2`'s sister.
- The bosun is preferably a man.

The staff were pensioners or homemakers. Their old occupation is kept in `sail_was` and `sail_was_role`, so a rerun puts
them back before it picks again.

| slot | who | age | occupation | household |
|---|---|---|---|---|
| `coach_head` | Rūta Kask (Рута Каск) | 70 | sail_head_coach (was pensioner) | t_p-t3h2_2-05 |
| `coach_kids` | Meiling Chen (Мэйлин Чэнь) | 35 | sail_coach (was homemaker) | t_p-t3h3_1-04 |
| `coach_juniors` | Carmen Ferreira (Кармен Феррейра) | 48 | sail_coach (was homemaker) | t_p-unite_1-22 |
| `bosun` | Hamish Mansour (Хэмиш Мансур) | 67 | sail_bosun (was pensioner) | t_p-t3h2_4-10 |
| `kids_1` | Ananya Belousova (Ананья Белоусова) | 10 | pupil | t_p-t1h2_2-01 |
| `kids_2` | Wei Nguyễn (Вэй Нгуен) | 10 | pupil | t_p-wave_6-01 |
| `kids_3` | Santiago Zhang (Сантьяго Чжан) | 9 | pupil | t_p-serpentine_3-14 |
| `kids_4` | Tiago Romano (Тиагу Романо) | 8 | pupil | t_p-unite_9-15 |
| `kids_5` | Ama Yavorska (Ама Яворская) | 7 | pupil | t_p-unite_3-16 |
| `kids_6` | Sachiko Dubois (Сатико Дюбуа) | 7 | pupil | t_p-serpentine_2-29 |
| `kids_7` | Haruki Bauer (Харуки Бауэр) | 7 | pupil | t_p-serpentine_2-13 |
| `kids_8` | Hiroshi Papadopoulos (Хироси Пападопулос) | 7 | pupil | t_p-wave_7-03 |
| `jun_l1` | Femke Bekele (Фемке Бекеле) | 17 | pupil | t_p-unite_11-18 |
| `jun_l2` | Ursula Virtanen (Урсула Виртанен) | 15 | pupil | t_w5-d041 |
| `jun_l3` | Małgorzata Svobodová (Малгожата Свободова) | 15 | pupil | t_p-riser2_0-06 |
| `jun_c1` | Rashid Yavorskyi (Рашид Яворский) | 14 | pupil | t_w5-d103 |
| `jun_c2` | Håkon Mortensen (Хокон Мортенсен) | 13 | pupil | t_p-unite_5-05 |
| `jun_c3` | Nurlan Okafor (Нурлан Окафор) | 13 | pupil | t_p-unite_9-24 |
| `jun_c4` | Freja Bautista (Фрея Баутиста) | 13 | pupil | t_w5-d096 |
| `jun_x1` | Yanka Nguyễn (Янка Нгуен) | 12 | pupil | t_p-wave_6-01 |
| `jun_x2` | Nour Zhang (Нур Чжан) | 12 | pupil | t_w4-d041 |
| `jun_x3` | Arjun Chen (Арджун Чэнь) | 12 | pupil | t_w5-d081 |
| `jun_x4` | Oksana Korhonen (Оксана Корхонен) | 12 | pupil | t_p-unite_5-03 |
| `adult_1` | Aiko Vinogradova (Айко Виноградова) | 28 | doctor | t_p-capsule_11-06 |
| `adult_2` | Gennady Lefebvre (Геннадий Лефевр) | 26 | station_barista | t_p-t1h1_0-02 |
| `adult_3` | Nino Girma (Нино Гирма) | 42 | away | t_p-riser1_4-01 |
| `adult_4` | Tiago Sargsyan (Тиагу Саргсян) | 21 | unemployed | t_p-serpentine_7-03 |
| `adult_5` | Yerlan Ozols (Ерлан Озолс) | 49 | artist | t_p-serpentine_5-15 |

13 parents of the children (group `kids_parents`, no slot) wait for them on the parents' bench.

Groups and roles (`sailing_members.json`; while a group has a programme its members do it, and a member's first group with
one wins):

| who | groups [group, role] |
|---|---|
| `coach_head` | adults coach, race officer, all coach, staff |
| `coach_kids` | kids coach, race coach2, staff |
| `coach_juniors` | juniors coach, race coach2, staff |
| `bosun` | kids, juniors, adults, race, all: bosun; staff |
| `kids_1..8` | kids, race_optimist |
| `jun_c1..4`, `jun_x1..4` | juniors, race_cadet, theory, crew |
| `jun_l1..3`, `adult_1..5` | juniors / adults, race_luch, theory, crew |
| parents | kids_parents |

A role turns the pupils' activity into its own through `roles`:
- `coach`: `sail_drill` → `sail_coach_launch`.
- `coach2`: in a race, `sail_race` → `sail_coach_mast`.
- `bosun`: afloat → `sail_bosun_watch`, ashore → `sail_bosun_park` / `slip` / `mend`.
- An empty mapping means the role skips that part.

### Their week

The phase clock is the rules' `SchoolSessionAt`, so the people change parts at the same minutes as the engine.
`Private/People/SailPeople.h` (plain C++) runs every 3 s and after a clock jump. It turns the date, the hour and the
conditions into programmes: `ProgramsAt` gives (group, activity) pairs, and `Apply` hands them to
`FWorld::SetGroupActivity`. A member's duty is then the programme, ahead of their own duties. The pull is strong: they
start it at once and break off a free-time activity within ~20 s. They still go to school, eat and sleep, because outside
the sessions nothing pulls.

- **Term (from the opening to May 31, September to the closing).**
  - Children: Tue/Thu 15:00-17:30, Sat 10:00-12:30. Juniors: Wed/Fri 15:00-17:45, Sat 13:00-16:00. Adults: Tue/Thu
    18:00-20:30, Sat 16:30-19:00.
  - The parts: change → rig → launch → afloat (hidden; the engine draws the boat) → land → de-rig → tea.
  - Each session's first part is called 24 min early (`LeadH`), so they walk there in time.
  - The timetable's `TimetableFitDaylight` cuts a session short in the dark: in late October the children come in before
    sunset.
- **Summer (June 1 - August 31).**
  - Children: Mon-Fri 10:00-12:30. Juniors: Mon-Fri 13:30-16:30. Adults: Tue/Thu 18:30-21:00. Saturdays as in term.
- **Regattas.**
  - Wednesday 18:00 (luches) and Sunday 11:00-15:00 (all classes): briefing, rig, launch, the races afloat, land,
    de-rig, prizes.
  - The opening, the closing, June 1 and the cup take whole days.
  - The head coach is the race officer. The other coaches are at the mast or in the launch. The bosun keeps watch.
- **Wrong wind.** The go / no-go is the engine's state. With `sail_shore` on, an afloat session runs ashore instead:
  change → shore lesson on the lawn → tea, with the coach at `sail_coach_shore`. A recall goes the same way, from the
  minute the boats come in.
- **Out of season.**
  - Fitting-out (the 14 days before the opening) and laying-up (the 7 days after the closing): the staff work 10:00-17:00
    (`sail_paint` at the trestles, `sail_layup` at the boat door). At weekends the `crew` group helps.
  - Laid up: the head coach's theory evenings, Tue/Thu/Sat 15:00-18:00, with the bosun mending. The `theory` group comes
    on Saturdays.
- **Staff hours.**
  - The bosun is at the boathouse 9:00-19:00 every day, all year (`sail_bosun_day`, staff role `bosun`). It meets
    hunger like the other day jobs (his sandwiches at the bench), so a meal does not leave the boathouse unmanned.
  - The head coach keeps her office Tue-Sat 10:00-13:00 in season (`sail_office`, `when` `sail_season`, role `coach`).
  - Otherwise they are at their sessions. Duty `days` count from Monday = 0.
- **Around them.**
  - Regatta days: `watch_regatta` (free time, `when` `sail_race`, more at weekends) fills the three spectators' places:
    the beach, the pier and the promenade.
  - Children's sessions: `wait_child` (`when` `sail_kids`, members `kids_parents`) seats parents on the bench by the
    boathouse.

### Activities

All 33 are free-time 0 (programme or duty only), except the last two. A `clip` key is a hint for the body clips part (D).
The activity loader ignores keys it does not know, and no manners entry binds `sail_*`, so today the pose is drawn: the
fallback is safe, checked by grepping `Private/` for `"clip"` (none) and `manners.json` for `sail_` (none). When D adds a
clip, a manners row `"doing": ["sail_rig"]` picks it up. The C++ needs no change.

| activity | place / slots | pose | flags | clip hint |
|---|---|---|---|---|
| `sail_change` | sail_school / sail_changing | stand | | |
| `sail_rig` | sail_school / sail_rig | stand | | Sail_Rig_Mast |
| `sail_launch`, `sail_land` | sail_school / sail_slip | stand | | Sail_Trolley_Push |
| `sail_drill`, `sail_race` | sail_school / sail_afloat | hidden | afloat | |
| `sail_derig` | sail_school / sail_rig, sail_wash | stand | | Sail_Hose |
| `sail_tea` | sail_school / sail_class | sit | | |
| `sail_shore_lesson` | sail_school / sail_lawn | look | | Sail_Knots_Sit |
| `sail_arrive` | sail_school / sail_door | stand | | |
| `sail_theory` | sail_school / sail_class | sit | | Sail_Listen_Class |
| `sail_briefing` | sail_school / sail_notice | stand | | Sail_Listen_Class |
| `sail_prizes` | sail_school / sail_podium_crowd | look | | Sail_Cheer |
| `sail_paint` | sail_school / sail_trestle | stand | | |
| `sail_layup` | sail_school / sail_boatdoor | stand | | Sail_Carry_Mast |
| `sail_coach_wait` | sail_school / sail_coach_door | stand | | |
| `sail_coach_rig` | sail_school / sail_coach_rig | stand | | Sail_Coach_Point |
| `sail_coach_slip` | sail_school / sail_coach_slip | stand | | Sail_Whistle |
| `sail_coach_launch` | sail_school / sail_launch_boat | hidden | afloat | Sail_Coach_Drive |
| `sail_coach_tea` | sail_school / sail_tea_table | stand | | |
| `sail_coach_shore` | sail_school / sail_coach_shore | stand | | Sail_Coach_Point |
| `sail_coach_class` | sail_school / sail_blackboard | stand | | Sail_Coach_Point |
| `sail_coach_brief` | sail_school / sail_coach_board | stand | | Sail_Coach_Megaphone |
| `sail_coach_prizes` | sail_school / sail_podium | stand | | |
| `sail_coach_mast` | sail_school / sail_mast | look | | Sail_Flag_Hoist |
| `sail_bosun_park` | sail_school / sail_bosun_park | stand | | Sail_Trolley_Push |
| `sail_bosun_slip` | sail_school / sail_bosun_slip | stand | | Sail_Launch_Hold |
| `sail_bosun_watch` | sail_school / sail_mast | look | | Sail_Watch_Sea |
| `sail_bosun_mend` | sail_school / sail_bench | sit | | Sail_Knots_Sit |
| `sail_bosun_day` | sail_school / staff | stand | duty, staff | Sail_Hose |
| `sail_office` | sail_school / staff | stand | duty, staff, when sail_season | |
| `watch_regatta` | sail_spectators / watch | look | free, when sail_race, Sat/Sun more | Sail_Cheer |
| `wait_child` | sail_parents / sail_parent | look | free, when sail_kids, members kids_parents | Sail_Watch_Sea |

New keys in `activities.json`, read by `FWorld::LoadActivities`:
- `members`: only members of that group take it.
- `afloat`: the person is in a boat.

### Places (`sailing_spots.json`, town_plan spots format)

- **`S-SAIL-SCHOOL`** (kind `sail_school`): the boathouse and its park, built from `school.points`. A slot's `reach` is its
  way on from the walk grid (through the gate, the park's aisle or a door), walked as a line. The walk grid does not know
  the boathouse's walls, so this is how people get in. The afloat slots stand at the slip's foot, reached from the slip's
  head. The staff slots are tagged `bosun` / `coach`.
- **`S-SAIL-WATCH-BEACH`, `S-SAIL-WATCH-PIER`, `S-SAIL-WATCH-PROM`** (kind `sail_spectators`): from `spectators_beach`,
  `spectators_pier` and the promenade.
- **`S-SAIL-PARENTS`** (kind `sail_parents`): 6 places by the park, outside the footprint.
- **`moved`**: the two `S-BEACH` sit_ground slots inside the footprint went along the shore, (156.01, 883.9) → (156.01,
  869.4) and (153.46, 897.2) → (153.46, 880.7). Only `town_places.json` changed: `public_spaces.json` belongs to
  `tools/public_spaces.py` and keeps the old positions. `check_town_data.py` reads this record when it compares the two.

`FWorld::Load` loads `sailing_spots.json` after the town's places, then `sailing_members.json` (`LoadMembers`).

### The engine's query

```cpp
UFUNCTION(BlueprintCallable, Category="People|Sailing")
void UPeopleLifeSubsystem::GetSailors(TArray<FLyudSailorNow>& Out) const;

USTRUCT(BlueprintType) struct FLyudSailorNow   // Public/People/PeopleLife.h
{ FName Person; int32 Id = -1; FName Slot; FName Group; FName Activity; float AgeYears = 0.f; bool bAfloat = false; };
```

It lists every member with a slot who is at a programme now.
- `Group`: kids / juniors / adults / race (any `race_<class>`), all, staff, theory or crew.
- `Activity`: the life's activity id.
- `bAfloat`: the activity is an afloat one and they are doing it (or settling into it).

While `bAfloat` the life's own body is hidden at the slip's foot. The engine draws them in the boat (a coach in the
launch) and calls `SetPresentedExternally(Id, true)`.

### What the engine must set and present

- **Conditions.** Every few seconds the engine calls `SetCondition`, from `SchoolConditionsAt` and the day's states:
  - `sail_season`, `sail_kids`, `sail_juniors`, `sail_adults`, `sail_race`, `sail_shore` and `sail_fitout`. Fitout is
    not in the base contract, but F needs it.
  - `sail_shore` is on for a no-go and from a recall.
  - Optional: `sail_watch` / `sail_prizes`, and `SetGathering("sail_watch", ...)`.

  The people follow a session only while its condition is on, so the conditions are the engine's word. The subsystem's
  `UpdateSailing` loads `City/sailing.json` once and takes the date from `UGameCalendar`.
- **Talk.**
  - The staff's bodies carry the role's dialogue id as their `TalkId`: `Sail_coach_head`, `Sail_coach_kids`,
    `Sail_coach_juniors` or `Sail_bosun`, from the binding's `dialogue`.
  - They are talkable (no `NoTalk` tag), are not taken from the town's pool, and stay alive when out of range.
  - Quests use `talk Sail_bosun` etc.
- **`StaffOnShift("S-SAIL-SCHOOL", Role)`** works with either convention:
  - The slot names `coach_head`, `coach_kids`, `coach_juniors` and `bosun` find that one person at any programme part,
    afloat too (to seat the launch's driver).
  - The words part's roles `coach` and `bosun` find whoever is on duty or at an ashore part.
- **Bodies.** `sail_*` poses are stand, sit, look or hidden. The clip hints wait for D (see Activities).

### Tests

`tools/peoplesim/run.sh sailing` (`tools/peoplesim/sailing_people.h`, ~4 min) drives the whole town as the game does.
`LYUD_SAIL_ONLY=may|town|july|wind|season|dark` runs one part, and `LYUD_SAIL_TRACE=<key>` prints one person every five
minutes. The weeks live through their nights in 4 s steps. A clock jump (Resettle) leaves the townsfolk as tired as at
bedtime, and then the base sim's people flit between a duty and rest. That happens to anyone's school or work too, not
only the school's. It checks:
- The members: every sailor, crew and coach is bound, nobody twice, all of their group's ages. The staff talk ids are set.
- No other place's slot is inside the boathouse's or the park's footprint, and nobody stays at another place inside it.
  People walking through are counted and printed as a note (the walk grid, see Open issues).
- A May term week (May 11-17, 2026): attendance ≥ 85%. The children still go to school every weekday, eat, and are home
  by 22:00. Boats are out.
- The regatta Sunday draws spectators and racers, and the parents wait.
- The head coach is at the boathouse and found by `StaffOnShift` Tue-Sat 10-13. The bosun is found in his hours.
- The same Tuesday without the school: the non-members' person-minutes by kind of place move < 5% (1.7% now). By
  single place it is ~15%, because who sits on which bench is chance; that number is printed, not checked.
- A July holiday week (July 13-19): attendance ≥ 85%, the children eat and sleep, and the head coach is findable.
- A day past the luches' wind limit: the shore lesson, nobody afloat, and the children's coach teaching.
- Fitting-out (Sat April 11 and Wed April 15): nobody afloat. The staff work on the Wednesday; the staff and the crew work
  on the Saturday. A March Saturday: nobody afloat.
- Late October: the children go out but are never afloat after sunset.
- Afloat people are unseen, and no slot is overbooked.

Also `python3 tools/sailing/sailing_people.py --check`. `tools/run_all_suites.sh` has the rows `peoplesim.sailing` (slow)
and `sailing_people.check`. `check_town_data.py` and `check_data.py` know `sailing_spots.json`.

### Open issues

- `S-TOWEL-07` used to lie inside the park: `tools/public_spaces.py` now keeps towel spots out of the school's
  boathouse, park and slip (`in_sail_school`, the numbering of the other spots unchanged).
- The walk grid (`animal_world.bin`) does not know the boathouse. People get in by the slots' reaches. Once the grid is
  rebuilt with the building, the reaches still work.

### On the Mac

```
python3 tools/sailing/sailing.py && python3 tools/sailing/sailing_people.py    # only if the school's data changed; commit
python3 tools/sailing/sailing_people.py --check
tools/peoplesim/run.sh sailing
```

In the editor:
1. Open `sailing.school` with the clock at a Tuesday in May, 15:00 (Dev). Check that the children change, rig and walk
   the boats down, then vanish at the slip's foot.
2. Check that `GetSailors` lists them `bAfloat` and the engine shows them in the boats.
3. Talk to the bosun (`Sail_bosun`).
4. Set a Sunday 11:00 and look for spectators on the pier and the beach.

## Town: festivals, paper, radio, talk

What the town makes of the school: three festival days, a sailing column and notices in the town paper, a sailors'
forecast and results on the radio, ~80 townsfolk lines, five rumours about the hero and the letters that follow them.
None of it needs the school to be built: without the school's engine the paper and the radio simply say nothing about
sailing, and the festivals, notices and barks run on the calendar alone.

### Festivals (`Content/PeopleData/festivals.json`, `docs/festivals.md` "The yacht school's days")

| id | rule | phases (hours) |
|---|---|---|
| `sail_opening` | `weekday_on_after` 25 April, Saturday | flag 10–11 beach, parade of sail 11–11:45 pier, regatta 11:45–15:30 promenade, tea 15:30–17 beach |
| `sail_cup` | `weekday_on_after` 20 June, Saturday, 2 days | races 11–16 pier (both days), prizes 16–17 pier (day 2) |
| `sail_closing` | `nth_weekday` November, 1st Sunday | regatta 11–14:30 pier, prizes 14:30–15:30, boats in 15:30–16:30, flag down 16:30–17 (beach), bonfire 17–20:30 |
| `children_day` | (unchanged date) | new phase `optimists` 11–14:30 on the pier: the children's Optimist regatta |

`weekday_on_after` (new in `LyudFest::StartsOn`, helper `WeekdayOnOrAfter(Y, M, D, Wd)`): the first given weekday on
or after a date. Each day has a menu, flags and bunting on the pier, beach and promenade, four festival voices
(`fv_sail_<day>_{bring,grump,kid,elder}`), names in the main tables (`festival.sail_opening/sail_cup/sail_closing
.name/.desc/.today`), and the opening and the closing have quests (`fest_sail_opening`: the parade and the tea;
`fest_sail_closing`: the boats in and the bonfire). The cup is `cup_lyudmilovsk` in the school's data.

The dates agree with the school's `LyudSail::SeasonOpening / SeasonClosing / RaceDayOn` (festivalsim checks every year
2026–2060; `tools/festivalsim/run.sh sail [Y0 [Y1]]` prints the table):

| year | opening | cup (2 days) | children's regatta | closing |
|---|---|---|---|---|
| 2026 | Sat 25 Apr | Sat 20 Jun | 1 Jun | Sun 1 Nov |
| 2027 | Sat 1 May | Sat 26 Jun | 1 Jun | Sun 7 Nov |
| 2028 | Sat 29 Apr | Sat 24 Jun | 1 Jun | Sun 5 Nov |
| 2029 | Sat 28 Apr | Sat 23 Jun | 1 Jun | Sun 4 Nov |
| 2030 | Sat 27 Apr | Sat 22 Jun | 1 Jun | Sun 3 Nov |

### Engine facts: `Public/Sailing/LyudSailNews.h`

The paper and the radio ask through two free functions. They answer nothing until the school's engine registers
providers, so the town builds and runs with or without the school. The default implementation is in
`Private/Sailing/LyudSailNews.cpp`.

```cpp
struct FLyudSailNewsItem   // one class's racing on a day
{
	FName Event;            // sail_opening, sail_closing, optimist_day, cup_lyudmilovsk, wednesday, sunday
	FName Class;            // optimist, cadet, luch
	TArray<FName> Podium;   // up to 3: townsfolk key (npc.<key>.name), "hero", or NAME_None (a nameless sailor)
	float WindMs = 0.f;     // mean wind of the racing
	int32 Boats = 0;        // starters (largest race of the day in this class)
	int32 Capsizes = 0;
	bool bRecall = false;   // a general recall at any start
	int32 Day = 0;          // the event's day (the cup: 0 and 1)
	int32 HeroPlace = 0;    // 0 = the hero did not race
	bool bAbandoned = false;
};

struct FLyudSailMorning    // the morning's facts for the sailors' forecast
{
	int32 Season = -1;      // LyudSail::ESeasonState: 0 laid up, 1 fitting out, 2 open, 3 laying up; -1 unknown
	int32 Call = 0;         // 0 nothing, 1 sail, 2 reef, 3 race, 4 shore, 5 storm, 6 closed
	FName Reason;           // calm, wind, gust, thunder, fog, dark, ice, low_water (shore/closed days)
	FName Event;            // today's regatta or NAME_None
	FString EventTime;      // its warning signal "HH:MM"
	float WindMs = 0.f, GustMs = 0.f, FromDeg = 0.f;   // FromDeg: compass, 270 = from the west (off the sea)
	int32 Shift = 0;        // 0 steady, 1 veers, 2 backs, 3 dies away, 4 freshens
	bool bRecallRisk = false;
	FString BestHour;       // "HH:MM" or empty
	FString LowWater;       // "HH:MM" when the trolleys go far over the flats, or empty
};

using FLyudSailNewsProvider = TFunction<void(const UObject* WorldContext, int32 DayNumber, TArray<FLyudSailNewsItem>& Out)>;
using FLyudSailMorningProvider = TFunction<bool(const UObject* WorldContext, int32 DayNumber, FLyudSailMorning& Out)>;

LYUDMILOVSK_API void LyudSailNewsOfDay(const UObject* WorldContext, int32 DayNumber, TArray<FLyudSailNewsItem>& Out);
LYUDMILOVSK_API bool LyudSailMorningOf(const UObject* WorldContext, int32 DayNumber, FLyudSailMorning& Out);
LYUDMILOVSK_API void LyudSetSailNewsProviders(FLyudSailNewsProvider News, FLyudSailMorningProvider Morning);
```

`DayNumber` is the number of days since 1970-01-01 of the game's local date (`LyudFest::DaysFromCivil`, the same as
`LyudSail::SchoolDayNumber`). What the school's engine (ULyudSailing) still has to do:

- Call `LyudSetSailNewsProviders` in `Initialize`, and call it again with empty functions in `Deinitialize`.
- The news provider maps `SchoolNewsOfDay` to one item per class. For **today** it should give only races already
  finished: the radio's evening bulletin (after 16:00) reads today's results.
- The morning provider maps `SchoolForecastForSailors` and the season state.
- Fire the quest event **`sail towed`** (`ULyudQuests::Notify("sail", "towed")`) when the coach's launch tows the
  hero's boat home. The rumour `tow` hangs on it; the other rumours use the events already listed (`sail join`,
  `sail capsize`, `sail race_win`, `sail certificate`).

Who calls the functions:

- `ULyudTownPaper::BuildFacts` asks for yesterday's news and the morning's season.
- `ULyudMusic::RefreshFacts` asks for yesterday's and today's news and today's morning.

### Town paper (`TownPaperModel.h`, `tools/paper/strings_src.py` SAIL)

- **Town page sailing column** (after the cups):
  - a head;
  - the opening or closing feature;
  - one line per class: the podium by townsfolk name key, "the hero" or "a sailor of the school"; or "few finished";
    or "abandoned"; and "all abandoned" when every race was off;
  - the wind, once;
  - a recall, capsizes, and the hero's place.
- **Front page**: `front.sail_win` when the hero won.
- **Weather page**: a storm warning for sailors, when the season is open and the wind is 14 m/s or more.
- **Bills page**:
  - today's Wednesday or Sunday race (not on festival days);
  - the fitting out in April (season 1);
  - the laying up (season 3).
- **Other pieces**:
  - four archive pieces on the school's history;
  - four small ads;
  - six festival blurbs.
- **Notice boards** (8, via `x_notices`):
  - club: enrolment, opening, closing, winter theory;
  - school: enrolment, Optimist day;
  - lost & found: a lost item at the cup, a lost item at laying up.
- **Keys**: about 45 `paper.sail.*`.

### Radio (`MusicModel.h`, `tools/music/strings.json`: 58 `music.radio.sail.*`)

- **Morning weather** (before 12:00, on the school's days): the sailors' forecast. It gives:
  - the wind by its Pomor name from the compass (`dir.0..7`: сиверко, полуночник, … шелоник, побережник);
  - the speed and the gusts;
  - the sea state (`force.0..5`; white horses from 6 m/s);
  - the call (`call.sail / sail_any / reef / race / shore / storm / closed`) with its reason;
  - the shift through the day, a recall risk, and low water.
- **News bulletins**: yesterday's results in the morning, a race-day notice at noon, today's results in the evening.
- **Sign-on**: on the school's own days (opening, closing, cup, Optimist day), a special line.

### Talk

- **Barks** (`tools/barks/lines/18_sailing.txt`, 70 lines: 62 single lines and 8 in two pier talks):
  - spectators on the pier and the promenade;
  - parents on the beach;
  - children bragging and hurrying to the boathouse;
  - old men remembering;
  - sailors' weather;
  - winter longing and spring fitting out;
  - greetings to the hero for each rumour.
- **Festival voices**: 12 more lines in `17_festival_voices.txt`.
- **New weather words**: `windy` (the area's mean wind 8 m/s or more) and `calm` (under 1.5 m/s). They come from
  `ULyudWindSubsystem::GetMeanSpeed` through `LyudBarks::WindWords(float MeanWindMs, std::vector<std::string>& Out)`,
  which `ULyudTownTalkSubsystem` calls after `WeatherWords`.
- **Rumours** (`tools/rumours/rumours.py`, 19 kinds now). Each kind has paper and ask-in-shop lines and a letter
  postscript:

  | kind | event | rank | note |
  |---|---|---|---|
  | `sail` | `sail join` | 4 | once |
  | `capsize` | `sail capsize` | 2 | |
  | `regatta` | `sail race_win` | 8 | 0.3 chance of the paper |
  | `tow` | `sail towed` | 3 | |
  | `skipper` | `sail certificate` | 6 | once |

### Checks

- `tools/festivalsim/run.sh`: the new rule, each day's window, the cup's length, and the school's dates against the
  festivals' for 2026–2060 (140 days).
- `tools/papersim/run.sh` (36 checks):
  - the column on race days only;
  - the features;
  - townsfolk name keys on the podium;
  - the hero's front page;
  - the storm warning in season only;
  - today's race, the fitting out and the laying up;
  - nothing about sailing without the school.
- `tools/musicsim/run.sh`:
  - the forecast in the morning weather only;
  - the results in the right bulletins, the noon race notice, the sign-on specials;
  - at least 12 word families on air;
  - the podium's keys, the compass names, the sea by the wind;
  - nothing about sailing without the school.
- `tools/barksim/run.sh`:
  - every line within the bubble limits;
  - `windy` and `calm` skies;
  - every rumour kind has a greeting.

### Known gaps

- Not yet compiled in Unreal: the host suites build the models, but `LyudSailNews.cpp`, the `LyudTownPaper.cpp` and
  `LyudMusic.cpp` hooks and the `TownTalk.cpp` wind call still need a Mac build.
- The school's own spectator pull (`SchoolSpectatorPull`) and the festivals' `watch sea` phases both draw people to
  the pier on the opening, the cup and the closing. Part F should let the festival lead on those days, so the crowd is
  not counted twice.
- The pier sets `sail_watch_pier` and `sail_pier_talk1` fit nobody on barksim's sample day: the people sim seldom puts
  adults on the pier. They will fit once part F's spectator activities send people there.

## Engine: the boats

The boats' half of the engine (branch `yacht-school-engine-boat`): the dinghy, the coach's launch and the marks as
actors, the helmsman's HUD and view. Nothing here ticks by itself: `ULyudSailing` (the school's half) calls `Advance*`.
Not compiled yet (written in the cloud): see "Mac checklist" and "Open issues".

### Files

| file | what it does |
|---|---|
| `Public/Sailing/LyudDinghy.h` | the contract. Additions over the first version: `SetTutorHints`, `IsOnTrolley`, `HudData`, `HullFrame` on the dinghy; the `Loops` arrays (UPROPERTY) and `EndPlay` on the launch; the mark's `Body`, `BuiltKind`, `Clock`, leans, `bStowed` |
| `Private/Sailing/LyudDinghyImpl.h` | what the two pimpls hold, and `LyudSailKit`: the classes' drawing numbers (`FClassDef`, copied by hand from `blender/sailing/sockets.json` and `blender/humans/sail_grips.json`), assets loaded once and rooted, the code-built stand-in meshes, component helpers, the wake's foam pool, crew bodies |
| `LyudDinghyBuild.cpp` | the drawn boat: parts at their pivots (made once per actor; a pooled actor of another class only changes meshes), the stand-in boat built with `FLyudMeshKit`, the cloth variant by the boat's seed on slot `SL_Sail`, custom primitive data, the four levels of detail, the parts moved by the model's outputs (boom, the luch's mast, jib, rudder, tiller, the extension to the helm's hand, board, sheet ropes, telltales, masthead vane), the wake and the spray |
| `LyudDinghy.cpp` | the actor: owns `LyudSail::FBoat`, samples wind and sea, steps (full / 15 Hz / polar / towed), places the boat, telemetry, the hero at the helm (boarding, keys, seat, view, tutor), the HUD's data, sounds. Console `lyud.Sail.Debug`, `lyud.Sail.Easy` |
| `LyudDinghyCrew.cpp` | the people aboard: a townsperson's own `ANpcBody` held by the boat, the sailing clips by state, hands on the real extension and sheet (`SetBikeRider`), the life jacket on `spine_03` |
| `LyudSailHud.h/.cpp` | `FLyudSailHudData` (filled by the boat), `SLyudSailHud` (drawn), `ULyudSailCamera` (the view's roll), `LyudSailHud::Word` (a key's words, or the English draft while no table has it). Console `lyud.Sail.Hud` |
| `LyudSailLaunch.cpp` | `ALyudSailLaunch`: `LaunchDriveTo` + `StepLaunch`, hull, the outboard turning on its clamp, a signal flag streaming in the felt wind, wake, the driver (`Sail_Coach_Drive`), the outboard's four loops by `MixOutboard`, starter and kill-cord one-shots, `sail_alu_slap`, the whistle and horn signals |
| `LyudSailMark.cpp` | `ALyudSailMark`: one mesh riding the surface, leaning with the slope; the kinds with a flag swing downwind |
| `tools/sailing/strings_engine_needed.json` | 31 new keys with ru/en/ja drafts (points of sail, the tutor's hints, the HUD's labels and key map) for the words' part |

### Semantics the school's half relies on

- `Setup` leaves the boat `Parked` and hidden. `PlaceAt` puts it afloat (any state); it is drawn once its LOD is not
  `Parked`. `ParkAt` shows it still on its trolley (the transform is the GROUND under the trolley; the boat's origin
  rides `TrolleyZ` over it: 45 / 54 / 55 cm), sets `Parked`, drops the crew and steps nothing. `SetLod(Parked)` on a
  boat that was placed afloat hides it.
- `Advance` at `Near` (or with the hero aboard) steps every frame; at `Mid` (and `Far`, if called there) it accumulates
  to 1/15 s and draws the boat between the steps by its speed. `AdvanceFar` is one `StepFar` per call with the wind and
  depth refreshed every 0.5 s. `AdvanceTowed` is `StepTowed`.
- The hero's boat is always `Near` (`Board` and `SetLod` see to it). `Board` refuses a boat on its trolley.
- `SetCrew(Slot, Key, Age)` claims the person from the life at once (`SetPresentedExternally`), body or not, until
  `SetCrew(Slot, NAME_None)`, `ParkAt` or `Setup`. Slot 0 with an age also sets the model's `CrewMass` (`CrewMassFor`).
  A person whose `ShownModel` is empty has no body: the boat sails with nobody seen in it. Bodies exist at Near and
  Mid only; slot 1 is drawn in the cadet only.
- `SetAssist` flags are OR-ed with the player's `lyud.Sail.Easy` while he has the helm.
- `ShowHint(Key)` shows that key's words; `SetTutorHints(false)` silences the boat's own `LyudSail::Advice` hints.
- `SetHudTask`: the countdown runs down by itself between calls; pass 0 or less for none; a zero mark = no mark.
- Leaving: Space asks `CanLeave` when set; without it the hero may step out in under 1.1 m of water at under 1.5 m/s.
- The launch: `Advance` means the engine runs (cruise 0 = idling); `ParkAt` stops it, tilts the motor up and takes the
  driver's body out (the person stays claimed until `SetDriver(NAME_None)`). The driver's body and the engine's loops
  exist only within about 300-450 m of the player's view.

### Key map (the hero at the helm)

Polled from the player controller, nothing consumed; ignored while a screen is up or move input is ignored.

| key | gamepad | does |
|---|---|---|
| A / D | left stick X | helm: over at a hand's speed, centres itself when let go (faster the faster she sails) |
| W / S | left stick Y | sheet in / out |
| mouse wheel | | sheet a little at a time |
| LMB (held) | right trigger | let the sheet fly |
| E / Q | shoulders R / L | lean out / come in (automatic with `lyud.Sail.Easy` >= 1) |
| Z / X | D-pad up / down | board up / down a notch (by the depth itself with Easy >= 1) |
| Left Alt (held) | | bail (by itself with Easy >= 1) |
| Space (held) | A | capsized: stand on the board and right her. Otherwise: step out, where allowed |
| mouse | right stick | look round; RMB stays the binoculars |

The seat is a frame the boat moves: it crosses to the new windward deck in about a second on a tack or a gybe and goes
into the water by the board on a capsize. The view rolls with 35 % of the heel (capped at 14 degrees, eased, turned
into a pitch when he looks abeam), and tips 20 degrees while she lies on her side.

### HUD (`lyud.Sail.Hud 0|1|2`, default 2)

Bottom right: the wind rose, bow up: the no-go zone hatched red round the true wind (brighter when the bow is in it),
the wind's arrow, a tick for the apparent wind, the wind's speed, a green diamond where the next mark bears with its
distance over the rose. Left of it: the point of sail (red when by the lee), speed in knots and m/s, "Planing".
Mode 2 adds the gauges: heel (green to red), sheet with a green mark where the sail would draw best (red while it
flaps), board, water aboard. Middle of the screen: the tutor's hint (each advice at most once in 20 s, after it has
held 1.5 s), "Shallow water" with the depth, the capsize line with the righting bar. Top left: the school's task
panel; top middle: the countdown, large and pulsing in its last ten seconds. Bottom left: the key map for 16 s after
boarding. `lyud.Sail.Debug 1` prints the model's numbers. Hidden with `lyud.Hud 0` and under any screen; the helm and the sheet are deaf
under a screen only (with the HUD off she still sails).

### Levels of detail

The school chooses them; the contract's distances are Near to ~60 m, Mid to ~250 m, Far beyond.

| | steps | drawn | sound | cost a boat |
|---|---|---|---|---|
| Near | every frame, the sea at four points + the depth, one wind sample | every part (11-12 static meshes), extension, two sheet ropes, four telltales, the vane, wake + spray (one instanced batch), crew bodies with hand IK | up to nine loops (only the audible ones are attached; let go after 2 s of silence), all one-shots | ~16 component moves a frame, 5 sea samples |
| Mid | 15 Hz, one sea sample a step | the parts' LOD (ForcedLodModel 2), moved only on a step; no extension, ropes, telltales or vane; wake at a wider spacing; bodies with update-rate optimisation and no IK | only `sail_capsize` and `sail_gybe_slam` | one actor move a frame, ~10 part moves 15 times a second |
| Far | `StepFar` per call, depth and wind every 0.5 s | `SM_Sail_<C>_Far` (the hull, sail and mast alone when it is not imported), only heeled; no wake, no bodies, no shadows | none | one actor move and one rotation a call |
| Parked | none | hidden, or still on the trolley (rigged, bare, or under its cover) | none | nothing |

### Without the imported assets

Everything is null-checked and falls back (one log line per missing asset, `SAIL no mesh ...` / `SAIL no clip ...`):

- no `SM_Sail_<Class>_<Part>`: the part built in code (a lofted hull, spars, flat sails, foils), painted by the
  colourway; no `_Far`: hull + main + mast shown far off; no trolley / cover / rope: a rod frame / nothing / a built rope;
- no `SM_Sail_Launch*`, `SM_Sail_Mark/Pin/Buoy/MOB`, `SM_Sail_Flag_<id>`: built stand-ins (a plain coloured flag);
- no `A_Human_Sail_*` clip: the body sits on the side deck in a seated life clip (`SitIdle`, else the owner's), hands
  free; with no seated clip either the body is hidden;
- no life jacket prop: `SM_Sail_LifeJacket_Worn`, else none;
- no sea actor: the boat floats at its actor height in 100 m of water; no sound pools: silence.

### Console

`lyud.Sail.Hud 0|1|2`, `lyud.Sail.Debug 0|1`, `lyud.Sail.Easy 0|1|2` (0 nothing automatic; 1, the default: weight,
board and bailing look after themselves; 2: the sheet too, and she cannot capsize). The school's half registers the
rest (`lyud.Sail.Fleet`, `Board`, `Lesson`, `Race`, `Capsize`, ...).

### Mac checklist

1. Build. Expect first-compile errors in the six new .cpp files (none was compiled; see the risks in the hand-over).
2. Import: `unreal/scripts/import_sailing.sh`, the clips and props of "Clips > Mac steps", the sounds' pools.
3. Look, with the school's `lyud.Sail.Board` on each class:
   - the parts sit at their pivots; the boom swings to the lee side; the cadet's board swings UP into its case as it is
     raised (if it swings down, flip the sign of the 80 degrees in `MoveParts`); the jib turns about its stay;
   - the sail bellies to leeward (custom data 0 is sent negated) and shivers when luffing; number and tint show;
   - telltales: green to starboard, red to port, streaming aft when trimmed, lifting when it is wrong;
   - the helm's hands on the extension and the sheet; the extension points at the hand; the jacket sits on the chest;
   - tack and gybe: the crew crosses, the hero's seat crosses; capsize (`lyud.Sail.Capsize`): the fall, the swim, the
     righting, the climb back in; the view;
   - the HUD in ru / en / ja once the keys are in the tables; `lyud.Sail.Hud 1`, `0`;
   - a boat on its trolley (rigged, covered); the launch with its driver, flag, wake and engine note; the marks.
4. Bench: at the slip looking out to sea, `stat unit` with nothing afloat, then `lyud.Sail.Fleet 22`. Note game and
   draw ms for both, and with the whole fleet at Near (sail into it), against main. The parts are out of Lumen and the
   distance fields; shadows are off at Far.

### Open issues

- The school ticks after the actors, so the boat calls `AHeroCharacter::SyncSeat()` once it has moved the seat
  (`HeroFrame`): the hero does not trail her by a frame.
- At the helm the hero's hand is taken (`AHeroCharacter::IsHandTaken`): the thing he held is put away, so the left
  button (the sheet), Q and E (his weight) no longer use, throw or put away what was in his hand.
- The hero keeps his own animation at the helm (HeroAnimInstance cannot play the sailing clips): first person, so only
  his shadow tells. No first-person hands on the extension.
- Crew positions were not seen in the engine: the body origin, the capsized frame's origin (the board's root, the
  hull's draught off the centreline) and the launch's seat (thwart at x -185, top 31 cm) are read from the scripts'
  numbers. The optimist and the cadet use the luch's capsize and climb clips; only the luch's helm and the cadet's crew
  have crossing clips (the others cross-fade between the two sides' loops).
- `PlayEffect` uses each pool's own attenuation: the whistle and the horn carry as far as their pools say.
- The launch's driver gets no `TalkId` (the school knows the role's dialogue id; set it on the body if he should talk).
- Telltales ride a guessed belly offset (5 % of the chord); tune `MoveParts` against the imported cloth.
- The school's half has its own section below and its own keys file (`tools/sailing/strings_school_needed.json`).

## Engine: the school

The school's half of the engine (branch `yacht-school-engine-school`): `ULyudSailing`, a `UTickableWorldSubsystem`
that runs the school by the rules of `SailSchoolModel.h` on `Content/City/sailing.json`, with the boats of "Engine: the
boats". Not compiled yet (written in the cloud): see "Mac checklist" and "Open issues". The fleet's brain is plain C++
and IS tested on the host (`tools/sailfleetsim`).

### Files

| file | what it does |
|---|---|
| `Public/Sailing/LyudSailing.h` | `ULyudSailing` and the save object `ULyudSailingBook` (key `Sailing`) |
| `Private/Sailing/LyudSailingState.h` | everything the subsystem keeps between ticks, in plain C++ behind a `TPimplPtr` (the rules' data, the log, the brain, the hero's outing, the race of the day) |
| `Private/Sailing/SailFleetModel.h` | `LyudSail::FFleetBrain`, engine-free: every helmsman's orders (out of the corridor, the drill, the race, home), the launch's jobs (lead, stand by, rescue, tow, committee boat), the start sequence, OCS and the general recall, the trackers, contacts between hulls and with the pier, LOD buckets and budget, a member's skill and what a session teaches, an unwatched session by numbers |
| `LyudSailing.cpp` | life cycle, the clock's facts (2 s), the people's conditions (10 s), the decision and the recall, the hero (the acts at the desk, his boat, boarding, the recall, the area's edge, the night sail, lessons, the HUD's task), the boards' pages, the news' providers, the report, the save |
| `LyudSailingSite.cpp` | the boathouse and what stands in it (`Content/City/sailing_boathouse.json`), doors, the slip's boards down to today's water, the mast's flags, the windsock, lamps, the halyards' loop; a plain shed while the kit is not imported |
| `LyudSailingFleet.cpp` | the pool (a dinghy per hull of the data, the launch, 24 marks), who goes afloat and when, levels of detail, the brain's events turned into flags and sounds, the boats' places ashore, the session nobody watched |
| `LyudSailingRace.cpp` | a race day on the water: courses at each warning signal, the log, the wait between races, the town at the rail, the fanfare and the prize, the hero's race lines |
| `LyudSailingDev.cpp` | `lyud.Sail.*` commands and the F7 group `sailing` |
| `tools/sailfleetsim/` | the REQUIRED host test: whole sessions and races of the real data in the game's gust field |
| `tools/sailing/strings_school_needed.json` | new keys with ru/en/ja drafts for the words' part (one: `sail.board.hero`) |

Shared files touched: `Private/City/LyudCityThings.cpp` (a text whose `gen` begins `sail:` takes its pages from
`ULyudSailing::BoardPages`; such a text is not reported to the paper as read), `tools/city/content/x_sailing.json`
(collection `sailing`: `"code"` instead of `"by"`) with the regenerated `Content/City/interiors.json`,
`tools/run_all_suites.sh` (rows `sailfleetsim.quick`, and `sailfleetsim.test` as slow).

`Content/City/sailing_boathouse.json` is a copy of `blender/sailing/boathouse_layout.json`: after `boathouse.py`
changes the layout, copy it again by hand.

### The tick

`Tick` does nothing while `sailing.json` is missing or `lyud.Sail` is 0. Otherwise, in this order:

| stage | rate | what |
|---|---|---|
| `RefreshFacts` | 2 s | the date (or the forced season's stand-in day), the hour, the day off, the weather over the water of the session's area (wind: the mean at 10 m there, `ULyudWindSubsystem::GetWindAt(.., 10, true)` without its gust factor; gust = mean x (1 + gustiness)), the tide, the launch point on the real sea bed, the session and its phase, the decision (`SchoolDecide`, once, when a water session is first seen) and the recall (`SchoolMustRecall`, while its phase is on the water), the unseen race day's end (`SchoolResolveDay`, once: `ResolvedDay`), the mast's signal |
| `PushConditions` | 10 s | `sail_season`, `sail_kids`, `sail_juniors`, `sail_adults`, `sail_race`, `sail_shore`, `sail_fitout` from `SchoolConditionsAt`; `sail_prizes` (the phase `prizes`), `sail_watch`; the spectators' gathering and the prize-giving (`RaceWatchers`) |
| `TickSite` | 0.5 s | builds the site once within 400 m of the boathouse; shows it within 400 m, hides it beyond 460; re-lays the slip when the launch point has moved over 1 m; re-hoists the flags when the signal changed (`sail_flag_squeak`); turns flags and the sock downwind; lamps, the boat door, the halyards' loop |
| `TickFleet` | every frame within 1.5 km of the slip (1.65 km once a session is being watched), or wherever the hero's boat is out | `WaterControl` (begin / end a session's water, one boat pushed off every 7 s once her helmsman has come to the slip, the drill of the block, the race's stages); `ParkHulls` and the tide's new launch point (2 s); LOD buckets (0.25 s); the brain: `Think`, the boats' `Advance*`, the launch, `After`, the events |
| `TickHero` | every frame | boarding prompt and E, the outing's rules, the lesson's step, the HUD's task (0.5 s) |

Beyond 1.5 km (and the hero's boat ashore) nothing is stepped: a session on the water is taken off it at once
(`ResolveUnwatched`), the dinghies stay parked actors.

### Levels of detail and budgets

- Near to 60 m (kept to 72), Mid to 250 m (kept to 280), Far beyond (`FleetLodOf`); at most `lyud.Sail.NearBoats`
  (default 6) Near at once, the farthest of the rest go to Mid, the hero's own boat is always Near and counts.
- Near and Mid boats get the helmsman's `FControls` every frame (the boat steps Mid at 15 Hz itself); Far boats get
  `AdvanceFar(course, speed scale)` ten times a second, each on its own clock.
- The brain thinks for every unit afloat each frame (21 at most: the twenty members in the 8 + 4 + 9 hulls and the hero); neighbours are
  refreshed five times a second. Nothing is allocated per frame: the units' array is reserved (32), the events are a
  fixed array of 48, the sailors' list (`GetSailors`, 2 s) and the slip's transforms are kept arrays.
- Marks ride the waves within 180 m of the eye only.
- The site is one actor: about 120 static mesh components (cull 300 m), 12 shadowless point lights (lit after dark
  only), one instanced mesh for the slip (19 to 230 boards), 5 `ALyudDoor`, 5 flag quads. It is hidden beyond 460 m.

### What is statistical when the hero is away

- A lesson he does not see (farther than 1.5 km, or the fleet never made): at its water time's end each member of the
  group gets `FleetResolveSession` (seeded by the session's key and the member) and `FleetSkillGain` is added to what
  he has learned (`Learned`, saved, at most 0.12). Nothing is drawn; the people's life shows them by its own means.
- A race day he does not see to the end: `SchoolResolveDay` once the last race session's time is over (or at the next
  day's turn if he slept through it) fills the races that were not sailed in front of him; races that were are already
  in the log (`SchoolRecordRace` at each finish). `ResolvedDay` makes it once.
- Walking away from a session in full swing takes the boats off the water at once and the rest goes by the two rules
  above. Coming back within the same session's water time sends them out again from the slip.

### The hero's flow

1. **Join**: act `sail_join` at the coach's desk: the fee, the item `sail_card`, stamp `joined`, quest event
   `sail join`.
2. **Life jacket**: act `sail_jacket` at the rail takes one and puts it on (again: hangs it back). No boat is boarded
   without it worn (`sail.jacket.need`).
3. **Lessons**: act `sail_lesson` starts the next one when `LessonAvailable` lets it (else the gate's word). Shore
   lessons listen to the acts `sail_knot`, `sail_parts`, `sail_rig`. A lesson afloat puts his boat (the data's
   `hero_boat`, Luch number nine) afloat by the slip; **E** beside her boards (prompt `ui.sail.board`). The boat's
   keys are the boats' half's ("Engine: the boats"). The lesson runs as `FLessonRun`: its title, objective line with
   progress, countdown and next mark go to the boat's HUD (`SetHudTask`), its hints to `ShowHint`; buoys and the
   lesson's own course come from the mark pool (16 to 23); the coach leads in the launch on `follow` objectives. The
   first lessons sail with the assists on.
4. **Hire**: act `sail_hire` (certificate, the hire's hours and weather, the jacket, the fee) puts the boat afloat.
   Stepping out within 70 m of the launch point ends the outing: miles, hours and capsizes go to the log
   (`SchoolAddSailing`), the boat back to her place. Stepping out anywhere else leaves her there: the launch tows her
   home and the bosun says so (`sail.hire.towed`); until then nothing else can be hired.
5. **Recall** (the session's recall, the hire's last quarter-hour before sunset, thunder, too much wind): a word and the
   HUD's line home. Coming in is noted (`SchoolNoteRecall`: stamp `recall`); five minutes ignored beyond 70 m and the
   launch takes him in tow: `sail.recall.tow` and the quest event `sail towed`.
6. **The water's edge**: six seconds outside every sailing area (and farther than 160 m from the launch point) a
   warning, 75 seconds and the launch comes.
7. **Racing**: act `sail_enter` on a race day (certificate, the entry fee, the jacket) puts the boat afloat and him in
   the fleet's next start: the warning, the countdown, OCS, the place and the next mark on the HUD; each race into the
   log. At the prize-giving (the phase `prizes`: `sail_fanfare` at the podium) a place in the first three of the day's
   table pays (4 - place) x the larger of the entry fee and the hire fee (the rules have no prize money: see "Open
   issues").
8. **Night sail**: with the head coach's leave (`lyud.Sail.Night 1`, `SetNightLeave`, or rank helm2) the hire works
   after dusk in a steady 1 to 6 m/s, hired until 23:00 (not between midnight and sunrise); the recall sounds from 23:30
   until sunrise. Three minutes out past the corridor's end send the quest event `sail night`.

Everything the rules say happened goes through one place, `Emit(FSchoolEvents)`: stamps
(`ULyudCityThings::GiveStamp("sailing/<piece>")`, each id written out in `LyudSailing.cpp` for `interiors.py`), quest
events (`ULyudQuests::Notify("sail", <target>)`), a new rank's toast.

### Console and developer mode

`lyud.Sail 0|1` (cvar: 0 stows the fleet, hides the site, clears the conditions), `lyud.Sail.NearBoats <n>`, and the
commands `lyud.Sail.Report`, `lyud.Sail.Season 0|1|-1`, `lyud.Sail.Board [optimist|cadet|luch]`,
`lyud.Sail.Lesson <id|next>`, `lyud.Sail.Race [wl|triangle|kids]`, `lyud.Sail.Fleet <n>` (0: everybody ashore and kept
there; -1: the timetable again), `lyud.Sail.Capsize`, `lyud.Sail.Rank <none|yunga|helm3|helm2|helm1>`, `lyud.Sail.Kit`,
`lyud.Sail.Night 0|1`, `lyud.Sail.Off` (toggles `lyud.Sail`). The F7 panel's group `sailing` has the thirteen actions
of "Dev mode" above as `LyudDev::FAutoAction`s that call the same functions (`wind`: `lyud.Wind.Speed 6` and
`lyud.Wind.From 90`, again gives the weather's wind back; `easy`: `lyud.Sail.Easy 2`, again 1).

`lyud.Sail.Season 1` asks the rules about a July day of the same weekday (0: a January day): the timetable, the
conditions, the mast and the boats follow; the weather stays the real one, so winter ice or darkness still keeps the
boats ashore. `lyud.Sail.Fleet` and `lyud.Sail.Race` send a session of their own out whatever the timetable says (the
developer's session stands in for the hour's until its boats are home; a boat does not wait for her helmsman to walk
to the slip). A dev race on a day that is not a race day is not written into the log.

### Save

`ULyudSailingBook` under the key `Sailing`: `Journal` (`FSchoolLog::Save`: membership, lessons, rank, miles, races,
series, the last day's tables, stamps given) and `Memory` (`m1 ...`: the last resolved race day, the night leave, the
forced season, the hero's boat afloat with its place and whether he was aboard, hired, left elsewhere, a night outing,
the day he entered a regatta, today's session decisions and recalls, what each member has learned). Loading gives
nothing to the pocket and tells no quest; every boat goes back to the park, and the hero's is put back where she was
(he in her) once the fleet exists. A new game clears the log.

### Cross-branch switches

- `__has_include("Weather/LyudWindsock.h")` (the wind-kites branch) only sets `LYUD_SAIL_HAS_WINDTELLS`, which so far
  changes one line of the log: the school flies its own sock either way. When that branch is in, register the pole
  with its subsystem there and drop the school's own sock (index 4 of `MastFlags`).
- No kit meshes (`SM_Sail_Boathouse` missing): a boarded shed of the same footprint with the two north doorways open,
  no props, no hinged doors; flags are plain coloured quads. A single missing prop is left out.
- No `ALyudSea`: depths come from the data's bed profile; no weather or wind subsystem: calm defaults (the school
  stays ashore).
- The gathering asks the people's life for the place kind `sail_spectators` and skips it on a day whose regatta
  belongs to a festival that is active (the festival leads its own crowd).

### Host test

`tools/sailfleetsim/run.sh [test]` (a minute and a half; `quick` 45 s): 285 checks, 0 failed. Skills by group and
their growth; LOD buckets and the budget; hull contacts and the pier; unwatched sessions (deterministic, more capsizes
near the limit); seventeen two-hour sessions, each group with two drills (kids 3 to 5 m/s, juniors 4 and 6.5, adults 6
and 8.5, from two or three directions: all ashore within 22 minutes of the recall, nobody over 15 m outside the area,
buoys laid, at most 10 contacts a boat, laps sailed); twenty-four races of the twelve cadets and luches, windward-leeward
and triangle, at 3, 6 and 9 m/s from eight directions, and four of the optimists at 4.5 m/s (everybody finishes, but for
one boat at most from 8 m/s up and among the optimists; the first inside the time limit, the last inside the finish
window, the worst start under 200 s late, nobody over 15 m outside the area, at most 30 contacts, all ashore within 30
minutes). Every session and race also proves that no hull comes within a metre of the pier or half a metre of the
moored rowing boats' line, nobody is out in the bathers' strip but in the corridor, and nobody sticks on the bottom
away from the beach, and every capsized boat is upright again within 3 minutes (2026-12-12: boats coming home with the board up slid to leeward along the shore through the
moorings onto the pier; now the crews wade her in once in wading water within 30 m of the trolleys, or when she makes
nothing toward the beach in the shallows, and the moorings are the brain's second obstacle). The winds given are the school's: means at 10 m (the sail feels the
wind at 2 m, about 0.8 of it, in the game's own gust field).

### Mac checklist

1. Build. Expect first-compile errors in the five new `LyudSailing*.cpp` (none was compiled).
2. `lyud.Sail.Report` at the school; `lyud.Sail.Season 1` in winter. Look at the site:
   - the boathouse stands on its floor, the props where the layout has them. **Rotated props** (masts on brackets,
     hanging sails: `rot_deg`) use a Blender-to-Unreal Euler conversion that was not seen: if they lie wrong, fix
     `LyudSailingSiteImpl::Turned`;
   - hinged doors face and swing the right way (the door's X is the layout's `out` with Y flipped);
   - the slip's boards run from the door's apron down to the water at any tide; flags at the masthead and the yard;
     the sock; lamps after dark; the halyards in a breeze.
3. `lyud.Sail.Kit`, `lyud.Sail.Board luch` (then `optimist`, `cadet`): aboard off the slip; sail out, step out by the
   slip (the outing ends), step out far away (the launch tows her home).
4. `lyud.Sail.Fleet 8`, `12`, `22`: boats push off one by one, sail the drill, marks laid; `lyud.Sail.Fleet 0` brings
   them home and up the beach. `lyud.Sail.Race triangle`: the sequence's flags and horns on the launch, the start,
   rounding, the finish, the boats home. With the hero's boat out he is in it: the HUD's race lines.
5. `lyud.Sail.Lesson first_sail` and on through the course; `lyud.Sail.Rank helm3`, then hire and enter at the desk.
6. A real day: a training session from the people's side (they come, rig, launch), a recall (raise the wind:
   `lyud.Wind.Speed 12`), a race Sunday with the town at the rail and the prize-giving.
7. Save with the boat out and aboard; load: she is where she was.
8. Bench with `lyud.Sail.Fleet 22` as in the boats' checklist; `lyud.Sail.NearBoats 3` and `12` against the default.

### Open issues

- **Part A, `SailModel.cpp` `Heading()` mode 1**: `const double Side = -Rel * H.Tack;` looks sign-inverted (a boat
  told to keep a lane on one side of the rhumb line heads for the other). The brain works round it (a very wide lane,
  close-reach approaches to the line); not changed here.
- Prize money is the engine's invention (see the hero's flow, 7): the rules and the data have none. Move it to
  `sailing.json` and `SailSchoolModel.h` if it stays.
- The layout's `boats` list (hulls on the hall's racks) is not drawn: the real fleet's actors stand in the hall's
  slots when the school is laid up and in the park otherwise, so the racks are empty.
- `lyud.Sail.Season` is saved with the game (`Memory`), like the rest of the school's memory.
- `lyud.Sail.Board` with another class gives the hero's unit that hull until the game is loaded again (the hire and
  the lessons then use her).
- `lyud.Sail.Capsize` pushes the boat's heel past the point of no return and lets the model take her over: a boat at
  Far (on her polar) or with `lyud.Sail.Easy 2` does not go.
- People are shown in the boats by the boats' half (`SetCrew`); a member whose helmsman has not reached the slip within
  four minutes of the launch's start sails anyway (nobody is left without a boat by a blocked path).
- The bell at the door is only a sound (`sail_bell_single`); the pools `sail_halyard_chorus_light/fresh`,
  `sail_flag_squeak`, `sail_fanfare` must be imported for the site to be heard.
- Events the brain raises outside its own tick (a recall ordered by the school, a race abandoned by it) are heard at
  the start of the next tick: `FleetEvents` runs before `Think` and after `After`.

## Words, quests, items (part G)

Everything the school says and everything in the boathouse the hero can touch. Sources and what they make:

| Source | Makes | Tool |
|---|---|---|
| `tools/sailing/strings.json` (rules, lessons, HUD, items, signs, dev), `strings_talk.json` (staff lines), `strings_quests.json` (quests) | `Content/Localization/sailing/strings_{ru,en,ja}.json` | `python3 tools/sailing/words.py` (`--check`) |
| `tools/sailing/things.json` (the boathouse's things, building frame of `blender/sailing/boathouse_layout.json`) | `tools/city/content/x_sailing_place.json` (section `places`: the place `S-SAIL-SCHOOL`) | `words.py`, then `python3 tools/city/interiors.py` |
| `tools/city/content/x_sailing.json` (acts, rules, texts, talk topics, the stamp set, its keepsake) + `strings/x_sailing.json` (their `city.*` words) | `Content/City/interiors.json`, the city string tables | `python3 tools/city/interiors.py` (`--check`) |
| `tools/sailing/icon_grids.json` | the pinned icon grid of the twelve items | `python3 tools/sailing/icons.py` (Mac / a machine that can reach the CDN) |

Order after any change: `words.py` -> `interiors.py` -> `sailing.py --check`, `check_localization.py`, `check_data.py`.

`interiors.py` got one new content section for this: **`places`** — a place that is not a plot of `city_plan.json`
(here the boathouse on the beach) with its own front point (UE metres), yaw, staff rows and things; everything else
(acts, rules, staff on shift, dev teleports) then treats it like any plot. `festival.sail_*` words are NOT here: the
town part keeps them in the main tables.

### Glossary (use these words everywhere)

| Thing | ru | en | ja |
|---|---|---|---|
| the school | ДЮСШ парусного спорта «Луч», школа «Луч» | the Luch sailing school | ヨット学校「ルーチ」 |
| the boathouse | эллинг | boathouse | 艇庫 |
| slip | слип | slip | スリップ |
| head coach / kids' / juniors' coach | старший тренер / тренер младшей группы / тренер юношеской группы | head coach / kids' coach / juniors' coach | ヘッドコーチ / ジュニア下級コーチ / ユースコーチ |
| bosun | боцман | bosun | ボースン |
| coach launch | тренерский катер | coach launch | コーチボート |
| boats | «Оптимист», «Кадет», «Луч» | Optimist, Cadet, Luch | オプティミスト、カデット、ルーチ |
| ranks | юнга, рулевой 3-го / 2-го / 1-го класса | ship's boy, helmsman 3rd / 2nd / 1st class | 見習い、三級 / 二級 / 一級舵手 |
| certificate | свидетельство рулевого | helmsman's certificate | 舵手修了証 |
| member's card | членская книжка (синяя книжка) | sailor's card | セーラー手帳 |
| sheet / tiller / centreboard / boom | шкот / румпель / шверт / гик | sheet / tiller / centreboard / boom | シート / ティラー / センターボード / ブーム |
| tack / gybe | поворот оверштаг / фордевинд | tack / gybe | タック / ジャイブ |
| capsize | оверкиль | capsize | 沈 |
| close-hauled / reach / run / in irons | бейдевинд / галфвинд, бакштаг / фордевинд / левентик | close-hauled / reach / run / in irons | クローズホールド / リーチ / ランニング / 風位に立つ |
| mark, start line | знак, стартовая линия | mark, start line | マーク、スタートライン |
| false start, general recall | фальстарт, общий отзыв | over early (OCS), general recall | リコール、ゼネラルリコール |
| life jacket | спасательный жилет | life jacket | ライフジャケット |

Staff are written by ROLE only: no personal name is in any line. The role words are `sail.staff.<slot>` and
`npc.sail_<slot>.name / .role` (slots `coach_head`, `coach_kids`, `coach_juniors`, `bosun`). The three coaches are
women and the bosun is a man (part F), so Russian lines of a coach use feminine forms and the bosun's masculine ones;
the hero is spoken to as a boy/man, as everywhere in the game.

### The boathouse's things (place `S-SAIL-SCHOOL`)

Thing ids are `S-SAIL-SCHOOL/<id>`; the act of each is the rule of the same name in `x_sailing.json`. "Engine" is
what `ULyudSailing` does in its act hook (`ULyudCityThings::AddActHook`, the hook runs after the act and may replace
the page's line); the data act already shows a sensible line by itself, so a thing works before the hook exists.

| Thing | Where | Act | What the data act does | Engine (hook) |
|---|---|---|---|---|
| `join_book` | classroom, on the coach's desk | **`sail_join`** | needs a coach on shift; shows the roll's line | `Act("join")`: fee, card, stamp `joined`, `Notify("sail","join")` |
| `lesson_plan` | classroom wall by the blackboard | **`sail_lesson`** | needs a coach; shows the plan | `Act("lesson")`: the next lesson or a `sail.lesson.gate.*` line |
| `hire_sheet` | boat hall, the sea wall | **`sail_hire`** | needs the bosun; shows the sheet | `Act("hire")` |
| `entry_list` | classroom, hall wall by the door | **`sail_enter`** | any hour; shows the list | `Act("enter")`: enters today's race |
| `life_jackets` | changing room, the rail | **`sail_jacket`** | any hour; a line (gives nothing itself) | `Act("jacket")`: takes / returns the jacket (item `life_jacket`, worn in its own `Vest` slot, over a coat) |
| `knot_board` | classroom, hall wall | **`sail_knot`** | the aim game (3 rounds); a win names one of five knots | `Act("knot")` -> shore lesson step 1 (count wins or just visits, the engine's choice) |
| `parts_boat` | the boat park (point `park_luch`) | **`sail_parts`** | 3 min, a line naming a part of the boat | `Act("parts")` -> shore lesson step 2 |
| `rig_boat` | the rigging lawn (point `rigging`) | **`sail_rig`** | 15 min with a fade, a line about rigging | `Act("rig")` -> shore lesson step 3 |
| `notice_board` | outside, north wall | **`sail_notice`** | reads text `sail_notice` (gen **`sail:notice`**) | `BoardText("notice")` |
| `results_board` | outside, beside it | **`sail_results`** | reads text `sail_results` (gen **`sail:results`**) | `BoardText("results")` |
| `bell` | classroom, by the door | **`sail_bell`** | rings (sound `sail_bell_single`), a line | `Act("bell")` |
| `emblem` | outside, over the door | `sail_emblem` | lines about the golden ray (quest `sail_emblem`) | - |
| `boat_door` | the sliding boat door | `sail_carry` | needs the bosun; 20 min: help carry boats in or out (lines by date) | - |
| `wash_tap` | outside, north wall | `sail_wash` | 10 min: hose a boat down | - |
| `signal_mast` | the mast (point `mast`) | `sail_mast` | lines: how to read the flags | (the engine shows today's signal on the mast itself) |
| `blackboard` | classroom | `sail_blackboard` | what is chalked on it | - |
| `flag_chart` | classroom | `sail_flags` | reads text `sail_flag_chart` (4 pages) | - |
| `coach_desk` | classroom | `sail_coach_desk` | needs a coach; talk topics (6) | - |
| `photo_wall` | classroom, south wall | `sail_photos` | ten captions, 1958 to last season | - |
| `trophy_shelf` | classroom | `sail_trophies` | the cups and whose they are | - |
| `book_shelf` | classroom, front desk | `sail_bookshelf` | reads «Школа яхтенного рулевого» (`sail_helm_school`, 8 chapters) | - |
| `log_book` | classroom, desk by the door | `sail_logbook` | reads the boathouse log (`sail_logbook`) | - |
| `barometer` | classroom, hall wall | `sail_barometer` | a line by the weather | - |
| `wind_display` | beside the barometer | `sail_wind` | lines about the anemometer | - |
| `tea_table`, `radio` | classroom | `sail_tea`, `sail_radio` | tea (10 min), the marine forecast by weather | - |
| `bosun_counter` | boat hall, the workbench | shop `sail_bosun` (`buy_sail_bosun`) | the bosun sells gloves, knot cord, the pocket book, a bailer; talk topics (6) | - |
| `old_hull` | boat hall, on trestles | `sail_old_hull` | needs the bosun; 20 min helping build the cadet (quest `sail_bosun_boat`) | - |
| `stove` | boat hall | `sail_stove` | warm up | - |
| `lockers` | changing room | `sail_lockers` | lines | - |
| `deck_view` | the starter's balcony (`spots.deck_view`) | `sail_deck` | 5 min watching the water (fog / night lines) | - |

The acts in bold are the ones the engine listens for. A `gen` hook is asked through the texts' gen call of
`ULyudCityThings` with the id after the colon (`notice`, `results`); when the engine answers nothing, the text shows
its written pages (the season's standing timetable; "no results yet").

### Words the engine shows

All in `tools/sailing/strings.json` (ru, en, ja; `{0}` in the same places): every key of
`tools/sailing/strings_needed.json` plus `sail.join.ok`, `sail.lesson.gate.<not_member|done_before|order|rank|hours|
race|weather|cold_water>`, `sail.hire.<ok|no_money {0}|closed|no_certificate|left_elsewhere|towed>`,
`sail.jacket.<need|taken|returned>`, `sail.race.<entered|no_money {0}|not_today|ocs|started|finish {0}|general_recall|
abandoned|prizes {0}>`, `sail.recall.<call|tow>`, `sail.area.<warn|launch>`, `sail.rank.new {0}`,
`sail.board.<notice|results>.<title|none|line {0}{1}{2}>`, `ui.sail.board`, `ui.sail.task.<race|pos {0}{1}|mark {0}|
start>`.

Sign words (`sign.sail.school_name`, `sign.sail.door_line1`, `sign.sail.door_line2`) are in the same file; the mesh
part's `blender/sailing/sign_strings.json` holds the proposal they were taken from and `tools/make_sailing_signs.py`
draws the textures.

### Items

Twelve, all in `LyudInventory.cpp` (block "the yacht school"), words `item.<id>.name / .desc`, icons from one pinned
4 x 3 grid (`tools/sailing/icon_grids.json`):

| Id | What | Kind | Comes from |
|---|---|---|---|
| `sail_card` | the member's card | keepsake | given by the engine on joining |
| `life_jacket` | life jacket | wear, the `Vest` slot (over a coat) | the rail (`Act("jacket")`), returned there |
| `sail_gloves` | sailing gloves | misc | the bosun's bench, the sports shop (quest `sail_dry_kit`) |
| `knot_cord` | a metre of cord | misc | the bosun's bench (quest `sail_knots_town`) |
| `bailer` | bailer | misc | the bosun's bench (quest `sail_dry_kit`) |
| `sail_book` | «Школа яхтенного рулевого» | misc | the bosun's bench (the same text lies on the classroom desk; quest `sail_theory`) |
| `sail_pennant` | the school pennant | keepsake | the reward of the full stamp set |
| `brass_screws`, `yacht_varnish` | for the bosun's boat | misc | the hardware shop (quest `sail_bosun_boat`) |
| `lucky_whistle` | a child's whistle | quest | found on the slip (quest `sail_brave`) |
| `bottle_letter` | a bottle with a letter | quest | found on the shore (quest `sail_bottle`) |
| `race_mark` | a blown-away race mark | quest | found on the far shore (quest `sail_lost_mark`) |

Gloves change nothing in the physics (there is no grip number to turn): they are a thing to own.

### Stamps (collection `sailing`)

Fourteen pieces, given by the engine only (`ULyudCityThings::GiveStamp("sailing/<piece>")`): `joined`, `first_sail`,
`capsize`, `certificate`, `helm2`, `helm1`, `first_race`, `race_win`, `opening`, `closing`, `cup_lyudmilovsk`,
`miles_10`, `miles_100`, `recall`. Words `city.coll.sailing` and `city.coll.sailing.<piece>`; the full set gives the
item `sail_pennant` (reward `sailing`).

**When `Private/Sailing/LyudSailing.cpp` exists**: in `tools/city/content/x_sailing.json`, collection `sailing`,
replace the `"by"` field with `"code": ["unreal/Lyudmilovsk/Source/Lyudmilovsk/Private/Sailing/LyudSailing.cpp"]`.
`interiors.py` then checks that each piece is named in that file as the literal `"<piece>"` or `"sailing/<piece>"` (write
each out; do not build the id from a variable) and fails on a piece nobody gives.

### Dev mode

Group `sailing` (`dev.group.sailing`). Teleports `dev.tp.sailing.<school|park|slip|mast|pier_view>` plus the
boathouse's own (made by `interiors.py` for the place). Actions (`dev.action.sailing.<id>`, each runs a console
command of the engine):

| Action | Command |
|---|---|
| `report` | `lyud.Sail.Report` |
| `season` | `lyud.Sail.Season 1` (`0` shut, `-1` back to the calendar) |
| `board` | `lyud.Sail.Board luch` |
| `lesson` | `lyud.Sail.Lesson next` (or a lesson id) |
| `race` | `lyud.Sail.Race` (`[kind]`) |
| `fleet` | `lyud.Sail.Fleet 12` |
| `capsize` | `lyud.Sail.Capsize` |
| `rank` | `lyud.Sail.Rank helm3` |
| `kit` | `lyud.Sail.Kit` (card, jacket, gloves, bailer) |
| `wind` | `lyud.Wind.Speed 6` + `lyud.Wind.From 90` |
| `easy` | `lyud.Sail.Easy 1` |
| `night` | `lyud.Sail.Night 1` (the head coach's leave for a night sail; quest event `sail night`) |
| `off` | `lyud.Sail.Off` |

Fixed 2026-12-12: `Heading()` mode 1 read the tack's side the wrong way round (`Side = -Rel * Tack`; this tack points at
`From - Tack * Up`, so the mark is laid at `Rel * Tack > UpCog`): nobody ever tacked on a layline; boats sailed past it until
the mark lay 7 degrees free and reached in. `tools/sailsim` "the beat" checks it (24 beats: all tack, at most 0.62 of the room
to the layline out, was 0.88 and no tacks).
