# Sound polish audit, 2026-12-22 (branch `sound-polish-1222`)

One pass over how the game sounds: what plays nothing, what is cut, what clicks, what is badly levelled, the hard
transitions, attenuation and concurrency, the UI's sounds. Ranked by how audible each is, most audible first. Each line
says what was done on the branch (**fixed**, with the commit's subject) or that it is still open. Nothing here was heard
in the engine: the cloud cannot build or run Unreal, so every fix is listed under "What to hear" for the Mac.

How it was measured: `python3 tools/audio_levels.py` (new) reads every committed `audio/sfx/**.wav` through git-lfs
(no checkout, nothing rewritten) and prints peak, RMS and a BS.1770-style integrated loudness (K-weighted, gated) per
take, per pool and per group, the outliers, takes within a pool far apart, and each loop's seam. The DSP was checked in
`tools/audiosim` (`EXTRA_CXXFLAGS=-Wshadow tools/audiosim/run.sh test`: all pass, with a new check for the master level).

## Findings, most audible first

1. **Doors, the diner's sounds and a visiting bird's call had no attenuation at all.** `ALyudDoorBase::Play`,
   `ALyudDiner` (the plate, the mug on the tap, the pour) and `UBirdFlightSubsystem`'s bird call went straight through
   `UGameplayStatics::PlaySoundAtLocation` with no attenuation settings, and the imported assets carry none
   (`unreal/scripts/import_audio.py` sets only looping): every door any townsman opened anywhere in town was heard at
   full level and unplaced, as if at the player's ear. **Fixed**: a new `ULyudSoundscapeSubsystem::PlaySoundAt` plays a
   feature's own sound like a pool's (sliders, the near attenuation, ~80 m, a concurrency group of 12); the five callers
   use it.
2. **No concurrency limit anywhere.** No `USoundConcurrency` existed in the code: forty acts firing the same one-shot
   (a crowd's claps, the town's acts as the player walks a street, a pool's take fired twice in one frame by two paths)
   all stacked, louder and comb-filtered. **Fixed**: each pool gets its own group at its first one-shot (at most 6 at
   once, the farthest-then-oldest goes), `PlaySoundAt` one of 12; and the same pool twice within 35 ms at the same spot
   (1.5 m) plays once.
3. **The music's 4 s fade-in was cut to about 1.5 s.** `UpdateMusic` called `AdjustVolume(1 s)` on the playing cue
   every half second, which restarts the fader from where the fade-in had got to: every cue jumped in. **Fixed**: the
   level is followed every 0.1 s by `UpdateMusicLevel`, only when it changes, never shorter than what is left of the
   fade-in.
4. **Nothing made room for voices.** Talk lines (`ANpcTalkDirector`), passing remarks and quest speeches
   (`ULyudQuestDirector`) and the cable car's announcements (`PlayVoiceAt`) played over the music and the bed at full.
   **Fixed**: `NoteVoice` (weak, a handful at most): while a line plays the music dips ~6 dB, the bed ~2 dB and the
   room tones (the club's, the town's murmur, `ULyudCityThings`' rooms) ~2.5 dB, down in a quarter second, back over
   ~1.5 s after the last word.
5. **A voice cut by the next one clicked.** `StopVoice` and the quest director's three cuts called `Stop()` mid-syllable.
   **Fixed**: an 80 ms fade (the components are spawned auto-destroying, so they go when it ends).
6. **The pause menu stopped every sound dead.** `SetGamePaused` pauses every non-UI sound, the music and the bed with
   it, mid-phrase. **Fixed**: the music components and the bed are UI sounds now; `ULyudGameMenuSubsystem` calls
   `SetMenuPause`: the music goes on ~5 dB lower, the outdoors is heard muffled as through a window (enclosure 0.8,
   -3 dB), and both come back on close. The world's one-shots and loops still pause, as they should. The other way
   round, `SpawnSound2D` / `CreateSound2D` make UI sounds: a talk's line, a quest speech and the room tones went on at
   full under the menu; they are world sounds now and pause with it.
7. **Room tones cut between rooms.** `ULyudCityThings::SetTone` stopped the old room's loop dead before fading the next
   in: a moment of silence at each door between two different rooms. **Fixed**: a crossfade (the old component fades
   out auto-destroying while a new one comes up; at most two alive).
8. **Level outliers** (from `tools/audio_levels.py`; the median pool is -22.9 LUFS). Too loud for where they play:
   `sail_megaphone_squeal` -8.4 LUFS (the stand-in for `mic_feedback` in 4 acts), the three referee whistles -9..-11
   (`whistle_short` on the beach), `radio_pips` -11.6 (`morse_beep` in 9 acts), `radio_chime` -12.6, `radio_tune`
   -13.3, `door_bell` -13.4, `foghorn_far` -13.3, `kettle_whistle` -14.7 (10 acts), `music_box` -17.5. Too quiet:
   `sail_flag_light` -36.6 (`wind_soft`, 53 acts), `sail_sail_roll` -36.9 (`sheets_rustle`, 31 acts),
   `sail_megaphone_click` -35.7 (`camera_flash`), `pencil_scratch` -34.5, `vinyl_crackle` -35.8, `pack_open` -41.4.
   Within one pool: the diary's two "take out" sounds were 9 LU apart (one opening in two all but silent), its two
   "open" sounds 8.7; `hatch_open`, `swim_cough`, `cat_meow`, `collar_jingle` 6-9 LU. **Fixed** in data, not in the
   wavs: `Content/City/sound_gain.json` (written by `tools/audio_levels.py --write-gains`; 23 pool trims chosen in its
   `POOL_TRIMS_DB`, 22 takes pulled to within 1.5 LU of their pool, boosts kept under -1 dBFS peak), read once and folded
   into each take as it loads; every `PlayEffect`, `AttachLoop` and animal call carries it. Left alone on purpose: the
   yacht school's mix (`LyudSail::Sound`, tuned in `tools/sailsoundsim`), the spacecraft's and the funfair's loops
   (driven every frame), the train's horn (the loudest thing in town is right), and sounds a feature loads by path (the
   festival, the train, the bikes), which a pool trim does not reach.
9. **The cable car's motor and the lift's hum switched on and off.** The cabin's hum was spawned at full and stopped
   and destroyed at once at each station; the lift's hum `Stop()`ped at each floor and `Play()`ed at full. **Fixed**:
   `AttachLoop` takes a fade-in; the cabin's drive comes up over 1.2 s and runs down over 1.5 s (`ReleaseLoop`), the
   lift's over 0.4 / 0.5 s.
10. **The bed's master level stepped.** `P.Master` was applied per block as the game set it (10 Hz): a slider dragged
    came out in stairs, and the duck of (4) would have too; `lyud.Sound 0` and Europa's vacuum cut it mid-wave.
    **Fixed**: eased per sample over ~50 ms in `FAmbience::Render` (new audiosim check "a master step is eased, not cut").
11. **The fireworks' booms were 2D UI sounds.** `ALyudFireworks::Boom` used `PlaySound2D` (a UI sound by default):
    inside the head, from no direction, and booming on under the pause menu. **Fixed**: placed at the burst (direction
    only: its level already falls with the distance and it arrives at 343 m/s), pausing with the world.
12. **The underwater loop came in at half its level.** `ULyudSwimComponent` faded it in to 0.7 on top of its own 0.7.
    **Fixed** (fade level 1).
13. **Loop seams: clean.** No committed loop jumps at its seam (the worst is 1.9x the take's 99th-percentile step,
    `xing_bell`, a bell's strike). The ends that differ in level are rhythmic loops whose bar ends quieter than it
    starts (`drums_loop` -24 dB, `wfair_organ` -13, `sc_beacon` -15, `north_spring` -19.5): heard as the music they are,
    not a seam (`north_spring`'s quarter-second envelope is steady, -23..-39 dB round -29: its last 50 ms fall in a
    bubble's gap). One take peaks at 0 dBFS:
    `station_wheel_01` (fine at its 0.5-0.6 call volumes).
14. **Still silent** (`tools/city/silent_sounds_audit.py`): 16 ids play nothing yet, all waiting on recipes Dima hears
    first or on the Mac's import (docs/sound_backlog.md): `bag_punch bees_hive birds_morning brush_strokes choir_hum
    foosball_rattle footsteps_run frogs_reed leaves_rustle piano_chord plane_wood pool_splash radio_wall weights_clank`,
    and two unpooled act ids with no stand-in, `file_rasp` and `tools_clank`. Open (no new wavs on this branch).
15. **UI sounds.** The diary's sounds are the only UI sounds; they play through `PlayEffect` at the book (close, 3D),
    consistent, now levelled (8). The game menu, its buttons and the toasts make no sound at all. Open: a menu click and
    a page sound for the menu want a sound of their own first (no new assets here).
16. **Leaked loops: none found.** Every `AttachLoop` caller lets its loop go through `ReleaseLoop`, destroys it, or
    keeps one for good on its owner (the lift's hum, the station halls' loops, played and stopped by distance).

## What to hear in the engine (the Mac build)

- Esc in the open (wind, surf) and in a room: the music should carry on lower, the outdoors muffled; close: both back.
- A talk with someone while a music cue plays: the music dips with the first word and comes back after; skip lines
  quickly: no click.
- The start of a music cue (`lyud.Music.Next`): a slow 4 s swell, not a jump.
- Walk past houses while townsmen use doors: doors fade with distance and come from where they are.
- The diner's plate, the beer tap; a bird visiting the player.
- A cabin leaving and reaching a station: the drive spins up and runs down; the lift between floors.
- From a cafe into a different room: the room tones crossfade.
- The diary: take out, open, turn pages, shut, a few times: each about as loud as the others.
- Town acts: `wind_soft` and `sheets_rustle` acts now audible; `mic_feedback`, the beach whistle, morse, the kettle
  no longer piercing.
- Drag the master or ambience slider outdoors: smooth, no stairs.
- Diving: the underwater hum a little louder than before.
- A festival's fireworks: the booms come from where the shells burst (turn the head), and stop under Esc.
- Compile risks (written blind): `USynthComponent::bIsUISound` (LyudSoundscape.cpp, `Bed->bIsUISound = true`),
  `USoundConcurrency::Concurrency.MaxCount` / `.ResolutionRule = EMaxConcurrentResolutionRule::StopFarthestThenOldest`
  (include `Sound/SoundConcurrency.h`), `FJsonObject::TryGetObjectField(TEXT(...), const TSharedPtr<FJsonObject>*&)`.
