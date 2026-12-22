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

## Round 2 (branch `sound-polish2-1222`, on round 1)

Most audible first. Measured with `tools/audio_levels.py` (now also `--voices`, `--birds`) and the DSP in
`tools/audiosim` (`EXTRA_CXXFLAGS=-Wshadow run.sh test`: all pass, a new scene `floor_steps`), `tools/citysim/run.sh`
(762 pass). Nothing heard in the engine.

1. **The interface made no sound** (finding 15). **Fixed**: `ULyudSoundscapeSubsystem::PlayUI` (UI sounds, effects
   slider, about -30 LUFS, cooldowns; a press and what follows one sound): focus moves by keys or a pad (Slate's
   `OnFocusChanging`, no Slate edits), buttons and choices, Back, the menu opening and closing, the volume sliders (a tick
   each twentieth, at the new level, pitch rising), the HUD's notes, quest news and a quest done. Stand-ins from the
   committed takes: the spacecraft panel's lamp tick, toggle, relay and chime (`tools/spacecraft/sounds.py`, dry and
   short), the diary's page. One-line calls in `SLyudGameMenu.cpp` (MakeButton, MakeCycler, Back), `LyudSettings.cpp`,
   `LyudGameScreen.cpp`; nothing in `SLyudHud.cpp`.
2. **The voices were 10 LU apart by speaker** (-23.5 LUFS Guseva .. -13.7 girl_b, -12.9 the cable car's announcer; the
   same in ru, en and ja; a speaker's lines within 1-3 LU). **Fixed**: a trim per speaker toward -20 LUFS (the
   public-address voices -16), at most -8 / +3 dB, a boost never past -1 dBFS (the hero, Sato Yuki and Korneeva stay ~2 dB
   under: their peaks are near full scale), in `sound_gain.json` "voices", applied by `VoiceGain` in PlayVoiceAt, the
   talks and the quest speeches.
3. **The birds' songs were 15 LU over a voice** (calls -22 .. -5 LUFS, all peak-normalised). **Fixed**: per-call trims
   toward -13 LUFS ("assets", `AssetGain`) in UBirdLife, the player bird and the visiting bird.
4. **No footsteps indoors.** **Fixed**: four floors in the bed's footstep voice (boards with an occasional creak, tiles with
   the room's slap, linoleum with a rubber squeak, carpet), from each room tone's new `"floor"` (all 17 tones; linoleum
   where no tone is near). audiosim: each floor heard at about the earth's level, carpet softest, tiles brightest.
5. **No space indoors.** **Fixed**: a reverb by the floor (`ActivateReverbEffect` with four code-built `UReverbEffect`s,
   1.1 s tiles .. 0.4 s carpet), off outdoors, under water, on Europa, in flight; let go at Deinitialize (the device keeps
   it across worlds). Placed effects only. `lyud.Sound.Reverb 0` for A/B.
6. **Music between places.** **Fixed**: a mood must hold 3 s before it ends a cue (a doorway no longer cuts the music
   twice); a cabin, carriage or kiosk with the open sky round keeps the outdoor moods (was: club music on every cable car
   ride); a festival's tune within 100 m holds the ambient music (they played together); after any hold the ambient
   music waits 12 s; under water the music is low-passed and lower. Checked and fine: records, radios, the ship's band,
   Topi, the spaceflight already hold it; the pause menu (round 1). Sleeping has no music path of its own.
7. **Windows.** `SetNearWindows` was already called by every room tone (the doc said not); the shops, counters and the
   shut cafe had none: they hear the rain on their shop windows now.
8. **Silent ids** (16 -> 6): ten get a committed stand-in (docs/sound_backlog.md). Still silent: `birds_morning`,
   `choir_hum`, `piano_chord`, `footsteps_run`, and `bees_hive`, `frogs_reed` (nothing plays them yet).
9. **Sliders.** The rooms' `ToneLevel` already took the ambience slider; the town's far murmur took the effects one.
   **Fixed** (ambience).

Open: no umbrella the hero holds (only the store's lost umbrella, a quest thing) so `SetUmbrella` has no caller; the
interface's own sounds and the four silent acts want recipes Dima hears first; `footsteps_run` (others running) could use
the floor DSP placed at the runner, a later job; the NPC talk lines are 2D, so they get no room reverb while PlayVoiceAt's do.

### What to hear in the engine (round 2)

- Esc: a toggle as the menu opens; arrows / d-pad between items: soft ticks, a held d-pad not rattling; Enter: a click;
  Esc back: a relay, once (not click + relay); drag the effects slider: ticks rising, at the level being set.
- Pick something up (a soft tick), a quest's next step (a diary page), a quest done (three rising notes).
- A talk with Orlova or girl_b next to Guseva: about as loud; the cable car's announcer a little over a person.
- A robin singing near a talk: under the words now.
- Walk in the library (boards, a creak now and then), a cafe (tile clicks, a ringing room), a block of flats (linoleum),
  out again (the weather's ground). `lyud.Sound.Reverb 0/1` in a cafe: doors and cups dry / in the room.
- A cafe in the rain by its windows, a shop's window too.
- In and out of a door quickly: the music goes on; ride the cable car: no club music; the fair's tune on the square: the
  ambient cue fades away and returns ~12 s after walking off; dive: the music muffled.
- Compile risks (written blind): `FSlateApplication::OnFocusChanging()` and its five-parameter lambda
  (`const FFocusEvent&, const FWeakWidgetPath&, const TSharedPtr<SWidget>&, const FWidgetPath&, const TSharedPtr<SWidget>&`),
  `FFocusEvent::GetCause()`; `UReverbEffect`'s fields (`Density`, `Diffusion`, `Gain`, `GainHF`, `DecayTime`,
  `DecayHFRatio`, `ReflectionsGain`, `ReflectionsDelay`, `LateGain`, `LateDelay`, `AirAbsorptionGainHF`),
  `UGameplayStatics::ActivateReverbEffect(Ctx, Effect, Tag, Priority, Volume, FadeTime)` / `DeactivateReverbEffect`;
  `UAudioComponent::SetLowPassFilterEnabled` / `SetLowPassFilterFrequency`; the plain `enum class ELyudUISound` in a UHT
  header. Behaviour risk: that the built-in reverb is heard at all depends on the project's reverb submix (UE5's audio
  mixer sends spatialized sounds by their attenuation's reverb send).

## Round 3 (branch `polish3-snd-1222`): the town and the coast through a day and every weather

How it was measured: `tools/audiosim/run.sh day` (new, `tools/audiosim/day.cpp`) plays whole days through the game's
own rules of the day, moved for it into plain C++ (`Private/Audio/SoundscapeDay.h`: the town's murmur, the crickets,
the far one-shots' rates, the shore search; `ULyudSoundscapeSubsystem` calls the same functions), and the bed
(AmbienceDSP). Five places in map metres: the club's cliff top (85, 30, 43 m up, 55 m from the high-water line), the
promenade (125, 900), a town street (-450, 1000, sheltered, street trees), the pier's head (300, 905, over the flat),
the forest's edge on the upland over the club (-150, -120, 61 m up). Seven of the weather engine's own days (game seed,
Sept 2026 .. Aug 2027): clear summer 3 Aug, clear winter 2 Feb, windy autumn 24 Nov, rain 22 Oct, thunderstorm 31 Jul,
fog 5 Jun, snow 2 Jan. The wind at the ear from the wind model (2 m, the place's exposure, crowns among trees), the
sea's Hs from the sea-state wind, a 3 m tide over the 1:80 flat (the waterline moves ~240 m), the sun from the weather
model. Every half hour 4 s of the bed, each layer's level (dBFS), the stereo balance, the murmur's level (`town_far`
-24.6 LUFS x its gain), the far one-shots' rates, old rules beside new. `run.sh walk`: the surf from the cliff top down
the stair to the water. `DayTest` (in `run.sh test`) checks the rules hourly over the whole year at the five places.
The bed's levels are dBFS RMS (about LUFS for these broadband sounds); nothing was heard in the engine.

The day's headline (new rules; quiet = the bed's total RMS): a clear summer day on the cliff runs -54 dBFS at 6 h to
-34 at 13 h (the sea breeze), the night -45..-49 with the crickets the loudest layer (~-46) over the far surf (-57..-68)
and the town's murmur at -50..-67 until one; a still clear winter day in the town street is -55..-61 under the murmur's
-39.5 from 8 to 21 h; a gale on the cliff -25..-36 (wind 48 of 48 half-hours); rain on the pier -22..-36 (the breakers
behind, the slopping below). No place-day falls under -60 for more than an hour (the town street on a frosty February
night: two half-hours at -61). The wind's swings between half-hours stay under 6 dB except where a fog signal's blast
falls in the window.

Findings, most audible first (old -> new; each fixed on this branch unless it says open):

1. **The town's murmur kept the sun's clock, not the town's.** It rose at sun -4 deg and fell at +10: at 55 N that is
   2:50 am in June (222 place-hours a year of murmur between 1:30 and 4:30) and gone by 16:40 in December (the
   street's evening rush 17-19 h under 0.4 of full on 297 of 728 evenings). Now `Day::TownActivity`: up from 5:30,
   full 8-20 h (21 h in high summer), a third by 23 h, gone by 1 h: 0 small-hour place-hours, 0 dark evenings, never
   more than 0.05 of full in five minutes. It was also gated by the distance to the sea alone (80 -> 400 m): heard
   in the North's volcano country and the upland's forest, not at all on the promenade, and at the club it breathed
   with the tide (-99 at high water, -41 at low, the same afternoon). Now round the town (full within 700 m of its
   centre, gone past 1.8 km; 0 in the North, 0.78 from the forest over the club), stepping back to 0.45 by the surf,
   -45% in heavy rain, -30% in fog: the promenade's day -40..-46, the cliff's -41..-48.
2. **The surf came nearer in jumps, from the wrong place.** The ring search took the radius of the first ring that
   had water (3, 6, 12 .. 384 m) and whichever of its rays came first: walking from the cliff top to the water the
   surf stood at 192 m, 96, 48, 24, 12 whatever the real distance (up to twice it), stepped by up to 5.0 dB at each
   ring, and its pan was up to 45 deg off the nearest water. `Day::FindShore` halves along each hit ray to the edge:
   0.2 dB a metre, 3%, 0 deg (`run.sh walk`).
3. **The pier's head heard the waves breaking under its feet** (the nearest water 3 m below), at the beach's full
   crash. Over water the surf is now where the waves break (the water shoaling under 1.3 Hs toward the beach, ~150 m
   behind) and the bed's new `OverWater` voice slops round the piles (seeded slops by the sea's height): the pier's
   surf voice 0.009 -> 0.017 with the slopping, under the beach's 0.038.
4. **The fog signal drowned everything 1.5 km round.** -17 dBFS at the club's cliff (450 m), -23 in the town street
   (1.5 km): over a near thunderclap and every spoken line (~-20 LUFS). 9 dB lower: -25 dBFS at 450 m, still the loudest
   thing in a fog (the day tables' fog days: total max -17.2 -> -24.3 at the cliff, -23.2 -> -31.6 in the street).
5. **Crickets.** The same ten singers every night of the game, leaning 2-6 dB to the left ear on every summer night
   (the bed's seed put most of them left); now drawn anew each night while silent (`Night`), in pairs across the ears:
   a dozen nights lean at most 2.4 dB, 0.05 dB on average, and differ 2x in loudness; 0.6..1 of the chorus by a seeded
   night. They sang on the wet sand and on the pier (537 place-hours a year) and in any wind; now not at the water,
   not over 9 m/s (the engine's summer nights are calm at these places, so a forced gale night is the check). Their
   dark ramp moved 0.12 of the chorus in five minutes at midsummer: now over 10 deg of sun, 0.10.
6. **Repetition of the far one-shots.** The buoy rang up to 16 times an hour per take (3 takes) on a breezy afternoon
   at the cliff and the promenade, the ships' foghorn 15 (2 takes) in fog, the far dogs 10.5 (4 takes) every night all
   night; now at most 6 of any take an hour (buoy 0.8 -> 0.3 a minute, foghorn 0.5 -> 0.2, the dogs 0.7 -> 0.3 and
   mostly in the evening, half as often in the small hours, a seeded night 0.3..1.25: nights differ by 48%, lost in a
   gale). Ships' horns and foghorns get 5% pitch apiece (other ships).
7. **The murmur's fade-in was cut to a second** (as the music's in round 1, finding 3): `AdjustVolume(1 s)` every
   second restarted the 4 s `FadeIn`. Now no adjustment until it ends, then a 3 s glide each second. Its one 20 s loop
   heard all day now wanders 0.8..1.12 in level every 5-11 s and each fade-in starts at a random point of the take.
8. **A change of what falls was a cut.** The weather's kinds are 0/1 at its type switches (drizzle, hail, showers), and
   82% of the rain's change of colour came in the first quarter second at a drizzle-to-rain switch; eased over ~12 s
   in the bed now: 4%.
9. **The dawn chorus switched** (tools/birdsim, BirdVoice): each species' song came on at full at its turn, dropped to
   a quarter in one second 1.75 h later, to 0.08 at sunrise + 4 h; the dusk song on and off; every bird's calls jumped
   tenfold at first and last light. All eased now (a blackbird's rate changes at most 0.37 a minute in a minute, was
   0.70; the order and the minutes from sunrise unchanged), a fading song hands over to the calls, and a wind over
   8 m/s quiets them (0.21 a minute at 14 m/s against 3.0). The birdsim suite's 13 failures are the ones it had before.
10. **Checked and fine.** No dead silences outdoors (above); the gale leaves headroom (-24.6 dBFS at worst); the
    seasons' leaves and the far surf are continuous through the day; the ship horns' rate (2.4 a take an hour) and
    the gulls (contact calls at a tenth at night, long calls only in the morning's first three hours) are right for the
    hour.

Open: the bed has no "room tones through windows" from the street (a lit window's radio or kitchen as you pass); the
town has one murmur loop for every hour (morning traffic and an evening's voices would want takes of their own,
Dima's); the far one-shots are not muffled indoors (only quieter); the tide in the sim is a plain 3 m cosine (the
game's own tide has springs and neaps); the murmur's level is the take's measured LUFS, not heard.

### What to hear in the engine (round 3)

- The town's clock: `Dev.Tp city.p_street_leaves` (or `town_road.square`), `Dev.Do time.dawn` (5:30): no murmur yet,
  rising by eight; `Dev.Do time.night` (23:30): faint, gone by one. In December at 17:30 (dark): the town still hums.
  `lyud.Sound.Debug 1` shows `day: town .. crickets .. dogs ..`.
- The North (`Dev.Tp north_beach`) and the forest over the club: no town; the club's cliff: the town far below, faint.
- The surf: from `south.cliff_lookout` / the club's cliff walk down `cliff_stair` to `beach_under_club`: it comes
  nearer smoothly, from where the sea is (turn the head); no jumps when crossing ~48 m and ~24 m from the water.
- The pier: `Dev.Tp wind_pier_head` (15:00): water slopping below, the breakers behind toward the beach, not under the
  feet; walk back to the beach: the breakers come up.
- Fog: `lyud.Weather.Preset fog` at the club's cliff: the diaphone loud, but a talk stays clear over it.
- A summer night (July, `Dev.Do time.night`, `lyud.Weather.Preset clear`) in a meadow by the club: crickets both sides;
  `Dev.Do time.plus_day`: another night, other crickets; on the pier and the wet sand: none; `lyud.Weather.Preset storm`:
  they stop.
- Drizzle to rain: `lyud.Weather.Preset drizzle`, then `lyud.Weather.Preset rain` (with `lyud.Weather.PresetBlend 0`):
  the hiss changes over seconds.
- Dawn in May in a garden: the chorus builds species by species, the robin first, and thins over half an hour, no
  switch.
- Compile risks (written blind): `UAudioComponent::FadeIn(Duration, Level, StartTime)` with a start time on a looping
  wave (`USoundBase::GetDuration()` reports the endless loop's 10000 s, so the take's ~20 s is assumed then),
  `FDateTime - FDateTime` -> `FTimespan::GetTotalDays()`, `FMath::FloorToDouble`, the forward declaration
  `namespace LyudAudio { namespace Day { struct FDayInput; } }` in the UHT header, a templated `FindShore` taking a lambda
  over `ALyudSea::DepthAt` (cast to double for `FVector`).
