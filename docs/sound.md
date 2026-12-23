# Sound

What the world sounds like and the music. Three kinds of sound, all CC BY 4.0 (`audio/SOURCES.md` lists every one):

1. **Procedural**: synthesised live from the world's state, in code (`Private/Audio/AmbienceDSP.cpp`, plain C++).
2. **Generated**: recorded-style sounds and music cues made once with pinned models (`audio/sounds.json`,
   `tools/gen_sounds.py`), committed as WAV with a sidecar per file, imported to `/Game/Audio`.
3. **Older self-made**: vent hum/air (`tools/gen_vent_*.py`), bird calls (`tools/birdsim/bird_calls.py`), voices
   (`tools/gen_voice.py`).

## The soundscape (`ULyudSoundscapeSubsystem`, `Public/Audio/LyudSoundscape.h`)

Starts by itself in every game world and spawns a transient holder actor with:

| Part | Driven by |
|---|---|
| Wind at the ear: rumble, whoosh, gust swells, aeolian whistle (f = 0.2 U/d) over ~8 m/s | `ULyudWindSubsystem::GetWindAt` at 2 m, sheltered 35% among trees; pan from where it blows; muted while the player is a bird in the air or on the ground (not in the camera's fly-in/out) |
| Leaves: grains of bright noise, rate ~ wind squared, crisper when dry; pine needle hiss | trees within ~35 m (`AProceduralForest::ForEachTree` + `AProceduralPlant`, 20 m grid built once), aspens/poplars louder; season: leaves from May, dry from September, mostly down by mid-November |
| Surf: each wave breaking (crash then wash), in sets, at the sea's period; calm-water slaps; the roar of the shore from afar; air absorption with distance; on a pier's deck or a boat the swell slopping round the piles below | `ALyudSea::DepthAt` rings around the listener find the nearest water deeper than 20 cm, then the edge itself along each ray (`LyudAudio::Day::FindShore`, 1 Hz); over water, where it shoals under 1.3 Hs toward the beach (the waves break there; `OverWater`); `WaveHeight()` x 0.8 breakers, period 2 + 3.6 sqrt(Hs) |
| Rain: bed + drops (ticks, puddle plips, leaf patter), roof drumming; snow nearly silent | `ULyudWeatherSubsystem::GetSky()`; an upward trace (10 m) for a roof |
| Field crickets, rate by Dolbear's law; each night other singers, in pairs across the ears | summer (mid-June .. mid-September) evenings and nights (sun from +4 to -6 deg), over 11-15 C, dry, not in a wind over ~9 m/s, not at the water's edge or on a pier, hardly under a wood's closed crowns (~0.15), 0.6..1 of the chorus by a seeded night (`Day::CricketChorus`) |
| Thunder: a train of claps when near, rolling rumble after distance / 343 m/s | `ULyudWeatherSubsystem::OnLightning`; the storm comes and goes with its episode (below) |
| The weather's own voices: hail, umbrella, windows, blizzard, snow hush, drips, iced twigs, sea ice, fog signal, footsteps | `ULyudWeatherSubsystem::GetModelState()`, see "Weather" below |
| Indoors: all of the above through walls (low-pass 18 kHz -> 280 Hz, -20 dB); under water nearly gone | `ALyudSky::IsPlayerOutdoors`, eased over ~1 s; `ALyudSea::IsCameraUnderwater` |
| Cats and dogs: bark (by breed), growl, whine, meow, hiss, purr where the animal is | `UAnimalLifeSubsystem::OnAnimalEvent`; puppies and kittens pitched up; max 4 a second, none past 120 m |
| Far one-shots placed 300 m off in their direction: ship horn, ships' foghorns (in mist), bell buoy (waves), dogs across the valley at night (most in the evening, half as often in the small hours, some nights restless, some quiet, none in a gale); at most six of any take an hour. The town's murmur by the town's clock (5:30 .. 1:00, a long summer evening), round the town (full in its streets within 350 m of its centre, half by 750 m: the Aton coast, the orchard, the club's hill; gone past 1.8 km), half as loud in Akademgorodok's lanes (`Day::CampusHush`), less by the surf, in heavy rain and fog; its level wanders, each fade-in starts elsewhere in the loop. The North's steaming cone grumbling under the Fumarole Valley: the bed's thunder voice at the cone's distance + 3 km and a sixth of a clap's level, a far low roll (`Places::VolcanoRumble`: within 1 km of it, every ~5 min at its foot, about one an hour at the meadows' edge, none at the gate or the hut, none in a gale) | Poisson clocks per kind, `Day::FarRates` and `Day::TownMurmur` (Private/Audio/SoundscapeDay.h) from the clock, the sun, the weather, the distance to the sea and to the town |
| People out of doors: the promenade's summer evening stroll and the market's morning (the weekend fair's wordless crowd `wfair_crowd`, quieter), from the nearest point of the promenade's walk or at the market shell, gone ~80 m off | `UpdateCrowds`: the street life's `prom_evening`; `Day::MarketCrowd` (7-14 h, weekends full, weekdays half, thinner in winter and heavy rain) |
| The computer club: room tone where its people are; typing, clicking, old consoles at the people | humans' `ASkeletalMeshActor`s (`/Characters/Humans/`) found once |

Volumes for the settings menu: `SetVolumes(Master, Ambience, Music, Effects)`. The ambience slider takes the bed, the
town's murmur, the club's room tone and the rooms' tones; the effects slider every placed sound, the voices and the
interface.

The mix around it (docs/audits/sound_polish_1222.md):

- every pool's one-shots have a concurrency group of their own (6 at once, the farthest-then-oldest goes) and the same
  pool twice within 35 ms at one spot plays once; a sound a feature loads itself (a door, the diner, a bird's call) plays
  through `PlaySoundAt`: the sliders, the near attenuation (~80 m), a group of 12;
- `Content/City/sound_gain.json` trims the level of a pool or one take (`<id>_<nn>`) that sits far from its kind, read
  once with the stand-ins and folded into each take as it loads; `tools/audio_levels.py --write-gains` writes it from the
  committed wavs (edit its `POOL_TRIMS_DB`), the wavs are never rewritten;
- a voice line (`PlayVoiceAt`, or `NoteVoice` for a line played elsewhere: talks, remarks, quest speeches) ducks the
  music ~6 dB and the bed ~2 dB while it plays;
- under the pause menu (`SetMenuPause`, from `ULyudGameMenuSubsystem`) the music goes on lower and the bed is heard
  muffled; the world's own sounds pause with it;
- `AttachLoop(..., FadeInSeconds)` brings a loop up from silence (the cable car's drive, the lift); `Vary` > 0 starts it at a
  random point of its take and at a pitch of 1 +- Vary, for a take many things play at once (the valley's 25 vents and
  steams on one `north_vent`, the vending machines and the diner's pie case on one `vending_hum`, the seven stations'
  halls, the cabins, the lifts, the fair's stalls, the restaurant's kitchen; docs/audits/sound_places_1223.md);
- the voices are levelled by speaker (`VoiceGain`: sound_gain.json "voices", `tools/audio_levels.py --voices`, toward
  -20 LUFS) and the birds' calls by call (`AssetGain`: "assets", `--birds`, toward -13 LUFS), at every player of them.

## Loading

Nothing of the soundscape loads on the game thread at a world's start (it was ~270 pools' takes, the music's cues and the
interface's sounds, one `LoadObject` each and one more failing one per pool; the Mac's new takes made it worse):

- **What exists** comes from the asset registry once (`ImportedAudio`: every package under `/Game/Audio`; an uncooked
  `-game` scans the folder first, as `ULyudPrefetch` does). A pool's takes are `S_<id>_01`, `_02`... while they follow on
  (`FindTakes`); a take, a cue or an interface sound not imported is never looked for with a load, and
  `LoadOrStandIn` goes straight to the stand-in for a `/Game/Audio` path the registry doesn't have.
- **The pools load in the background** (`UAssetManager::GetStreamableManager().RequestAsyncLoad`, one handle per pool,
  kept in `FPool::Load` until `Deinitialize`, which cancels the ones still running and lets go of the rest):
  1. at the head of the queue, at once: the groups heard in the first seconds (Club, Diary, Far, Animals, Transport) and
     the interface's nine sounds, so the club's room, the town's murmur and the first diary open are not silent;
  2. right after, at the normal priority: the rest of the town's groups (City, Funfair, Rounds, Nature, Food, Swim...);
     the music's cues with them (the first cue is not due before 8 s);
  3. on first use: the groups of a place or a pastime (Sailing, Ship, Europa, Winter, North, Topi, Restaurant, Fishing):
     the first `Pick` of one of their pools waits for that pool's takes (`RequirePool`, as the old lazy load did: such an
     event often comes once, the Europa hatch) and asks for its group's other pools after it in the background.
- **Until a town pool is in**, a one-shot of it (`PlayEffect`, the far sounds, the animals) plays nothing; a loop
  (`AttachLoop`) and `LoadOrStandIn` wait for that one pool's takes (or its stand-in's) instead (`RequirePool`: only that
  request is flushed, a few small sounds), since their callers start them once and keep them. Once in, everything plays
  as before: the takes in order with their `sound_gain.json` trims folded in (`FinishPool` -> `AddTake`), the pools'
  concurrency and the 35 ms double-trigger guard, the interface's cooldowns. The club's people (`UpdateClub`) are given
  their stations once their three pools are in.
- `lyud.Sound.PoolLoad` (read at a world's start): 1 as above; 2 the town's groups too on first use (less memory, the
  first of each one-shot silent); 0 the old way, every pool and cue waited for at the start (A/B).
- The flight home's Spacecraft set (`LoadPool` / `UnloadPool`) still loads on the spot, behind the cabin's fade, now
  without the failing load after its last take.
- The festivals' show sounds, their two tunes and the decorations' materials are asked from `ULyudPrefetch` only while
  a festival with shows is on or its first show is less than a game day away, or the weekend fair's Sunday fireworks
  are (`ULyudFestivalSubsystem::UpdateShowPrefetch`, once a game hour); they are let go when that is over, with the
  shows' own caches once no show or tune is running.
- The rooms' reverb (`UpdateRoomReverb`, 10 Hz) is activated only when the wanted space changes (a room's floor, in or
  out), never re-applied while it stays the same.

## Indoors

- **Steps on the floor**: indoors the player's steps sound on the room's floor instead of the weather's ground (the bed's
  footstep voice, `FAmbienceParams::Floor`): boards (the plank's knock over its hollow, one step in six or so a creak),
  tiles or stone (a hard click, the bare room's slap), linoleum (a soft slap, now and then a rubber squeak), carpet (a
  pad). The room tone says which (`"floor"`, docs/city_interiors.md "Room tones"; `SetIndoorFloor`), linoleum where none.
- **The room rings**: a reverb by the same floor (`UpdateRoomReverb`: four code-built `UReverbEffect`s through
  `UGameplayStatics::ActivateReverbEffect`, tag `LyudRoom`; tiles 1.1 s and bright .. carpet 0.4 s), let go outdoors,
  under water, on Europa and in flight. Only placed effects send to it; the music, the bed, 2D voices and the interface
  stay dry. `lyud.Sound.Reverb 0` for A/B.
- **Rain on the windows**: each room tone's `windows` share (`SetNearWindows`, the shops' windows too).
- **Places that are not town rooms** (`SetPlace(Owner, Floor, Space, Windows, Hush)`, called by the place while the
  player is in it, a town room's tone winning): the hero's room (linoleum, a dry small room, the club behind the wall:
  Hush 1 puts the club's room tone and people at 0.4), a station's hall (terrazzo, its ring, windows 0.4) and platform, a
  cabin (terrazzo, Space 5: a small hard box, 0.28 s; glass all round), the diner (tiles, linoleum's ring, windows 0.6).
  `SetPassage`: a station keeps the mood of the music that played outside. `lyud.Sound.Debug 1` shows `indoors: floor ..
  space .. place ..`.
- **The club's people**: each burst a new take (never the same twice running) at 0.8..1.1 of the level, then a breath
  or, one time in six, a longer stop (`Private/Audio/SoundscapePlaces.h`); the room tone under them (0.38), from a random
  point of its 20 s, wandering 0.85..1.08.
- A block of flats at night (23..7): the neighbour's radio off, a fridge (`flat_night`; a room tone's `"night"`), now and then
  the house settling or a tap upstairs.
- **Every room its own air** (docs/audits/sound_places_1223.md; `tools/audiosim/run.sh map`): the school, the clinic, the
  sanatorium, the clubs, the market hall, the barber's, the souvenir and photo shops, the kiosks, the lifeguard towers,
  the Far Light, the bridge house's offices, the boathouse and the sea wall's flats each have a tone of their own (they
  were one station-hall hush, or silence); public buildings after hours a wall clock (`hall_shut`). A room tone starts
  from a random point of its loop (not its first second at every door) and wanders 0.88..1.06 of its level, a new one
  every 7-16 s, glided over 4 s (`ULyudCityThings::TickTone`, `Places::ToneDrift*`).
- The walk through each place by hour and weather, and what was fixed: docs/audits/sound_places_1222.md "Indoors";
  `tools/audiosim/run.sh places`.
- Not yet: no umbrella the hero holds exists (the only one is the store's lost umbrella, a quest thing in the pack), so
  nothing calls `SetUmbrella` (`lyud.Sound.Umbrella` tests it).

## The interface

`ULyudSoundscapeSubsystem::PlayUI(Context, ELyudUISound, Value)`: UI sounds (heard under the paused menu) at the effects
volume, about -30 LUFS, from committed takes until sounds of their own are made (`/Game/Audio/UI/S_ui_<kind>_01` wins when
imported): the focus moving by keys or a pad (Slate's `OnFocusChanging`, cause Navigation) the spacecraft panel's lamp tick;
a button or a choice stepped its toggle; a screen back and the menu closing its relay, the menu opening its other toggle; a
volume slider a tick each twentieth, rising in pitch, at the new level; a HUD note a soft low tick, a quest's news a page
of the diary, a quest done the panel's three rising notes (`sc_chime` 02). Each kind has a cooldown (a held d-pad ticks,
not rattles), a press and what follows are one sound, a burst of toasts one. Callers: `SLyudGameMenu` (MakeButton,
MakeCycler, Back), `LyudSettings::SetVolume`, `ULyudGameScreen::Toast` and its quest news, `SetMenuPause`.

## Weather (`Private/Audio/WeatherVoices.h`, `AmbienceWeather.cpp`)

Everything here is synthesised in code from the weather engine's state (`docs/weather.md`), seeded, so the same weather
always sounds the same and nothing has to be generated or paid for. `ULyudSoundscapeSubsystem::UpdateWeatherVoices`
turns the state into the bed's inputs.

| Sound | What makes it | Driven by |
|---|---|---|
| Drizzle | fine drops: a soft high mist of a hiss, hardly any single ticks | `Precip` Drizzle / FreezingDrizzle |
| Rain, showers | the bed + drops as before; showers come in waves (the cloud's gusts) | `PrecipRate`, `Precip` Showers/Thunderstorm/..., `ShowerCells` |
| Hail, graupel | hard knocks, a few big stones among pellets, lower and louder on a roof | `Hail` when Hail/Graupel/Thunderstorm |
| Umbrella | every drop on taut cloth a "pock" over the head (~66 drops/s/m2 per mm/h), the trickle off the rim; snow only pats | `SetUmbrella(0..1)` (equipment), `lyud.Sound.Umbrella` |
| Window glass | indoors, rain ticking on the panes, more when the wind drives it (after the walls, not muffled) | `SetNearWindows(0..1)` (a place that has windows), `lyud.Sound.Windows` |
| Blizzard | snow driven by the wind hisses on everything (4-9 kHz, breathing with the gusts); a gale lifts fresh snow off the ground too | snowfall x wind over ~5 m/s; fresh lying snow in a gale |
| Snow hush | fresh soft snow swallows the highs of everything around (-65% over 2 kHz, -30% level at most); fog dulls the far things the same way, less | `SnowDepthCm`, `SnowDensity` (fluff hushes, old crust doesn't), `Fog` |
| Drips | the trees drip after rain and in fog (patter on leaves, plips in puddles); not when frozen | `Wet` once the rain stops, `Fog`, trees around |
| Thaw | eaves and icicles each dripping on their own beat (into a puddle, on a tin sill, on snow), quicker the faster it melts | `Melt` with snow lying |
| Iced twigs | after freezing rain, clusters of glassy clinks when the wind moves the branches | `Glaze` x trees x wind |
| Sea ice | "singing" chirps (flexural waves are dispersive: highs arrive first, so a crack is a whistle falling in pitch, longer the farther), booms of thick ice cracking, echoes round the floes; more as the air cools at night; floes grinding (stick-slip creaks) and brash clinking in a swell when the sea is half frozen | `SeaIceCover`, `SeaIceCm`, the air's cooling (C per game hour), `ALyudSea::WaveHeight`, from the shore |
| Fog signal | the lighthouse's diaphone: a deep reed tone ending in its grunt, two blasts a minute, darker with distance, echoed by the coast; the loudest thing in a fog but under a voice (~-25 dBFS 450 m off) | `VisibilityM` under ~2 km; the Mayak station (`ULyudTransportSubsystem`, "mayak") is the lighthouse; ships' horns in fog stay the generated `foghorn_far` |
| Footsteps | the player's strides outdoors (0.7 m walking .. 1.1 m running): snow crunching (a dense crackle of breaking crystals + the weight's thud), a soft "pff" in fresh fluff, a squeak in cold snow under -8 C (two ringing friction pitches), slush squelching, puddles splashing with bubbles, ice clicking and the sole's scrape, wet and dry earth | `SnowDepthCm`, `SnowDensity`, `TempC`, `Melt`, `Wet` (puddles over ~0.5), `Glaze`, standing on sea ice |
| Thunder's storm | strikes scatter round a centre that is ~11 km off as a thundery episode starts and ends and ~1 km in its middle | `RegimeProgress` in `ULyudWeatherSubsystem::Tick` |

A change of what falls (drizzle to rain, showers, hail with a thunderstorm: the weather's types switch) eases over ~12 s
in the bed, never inside a buffer.

Outdoors the steps sound on the ground underfoot (`FAmbienceParams::Ground`, `UpdateGround` from the character's movement
floor, `Day::GroundOf`): paving (the promenade's and the square's slabs, granite steps, the pier's concrete deck, any
built ground: the heel's click and grit), gravel (the park's paths: `ALyudPublicSpaces::GetBlockSkin`), boards (a thing
whose part or mesh is named boardwalk, plank, board, jetty, deck, belvedere, bird hide), and on the land's own ground by
`ULyudTerrainMask`: the forest floor's litter (twigs snapping, dry leaves crackling in the autumn), meadow grass (a
swish), sand on the dunes and within 2.5 m of high water (a soft hiss; wet sand's thud under the hour's wet line), else
earth. Snow, slush, ice and puddles still win; the rain soaks sand, grass and litter (docs/audits/sound_places_1222.md).

Footsteps take the snow underfoot from `ULyudWinterSubsystem::GetSnowDepthAt` (drifts; a cleared path keeps a thin
crunching crust while the winter's snow lies) and walk on the sea ice where `IsIceWalkable`. Indoors the steps are on
the room's floor and the rain ticks on its windows ("Indoors" above).

## Sound points (data only, not played yet)

Small fixed ambient sources as data: `tools/sound_points.py` -> `Content/Audio/sound_points.json` (map metres, a point a
line: the `sound` id of `audio/sounds.json`, a `radius` round the point the loop comes from, how far it is `audible`,
its `volume`, the `months`, `hours` or `night`, `min_temp_c`, `no_rain`). From the Aton coast's data (`tools/south.py`,
read only): the bees round the old orchard's hives (May-September, 9-19 h, dry, over 14 C) and five points along the
brook's runnels through the reedbed where frogs croak on warm spring nights (April-June, over 10 C). Still to do: a
reader in `ULyudSoundscapeSubsystem` (one looping component per point within `audible`, faded by the conditions; the
pools list in `LoadSounds` needs the group's ids added), and generating `bees_hive` and `frogs_reed` (specs pinned in
`audio/sounds.json`, group `animals`; `tools/gen_sounds.py --sfx bees_hive frogs_reed` on the Mac, 42 s of sound, ~$0.09). Rerun
`python3 tools/sound_points.py` when the orchard or the brook moves.

## Music

Ambient cues (`/Game/Audio/Music/MU_<mood>_<n>`, Stable Audio 2.5, seeded, all in or around D minor / D major / F major
so moods meet without clashing). The mood: `flight` (a bird), `club` (indoors), `storm`, `rain`/`snow`, `night`
(`snow` in winter), `dawn`/`dusk` (sun under 10 degrees), `sea` (within 60 m of the surf, or out over the water: the pier, a boat), `day`. A cue plays once,
then a silence of 50-160 s (15-40 s in the air); a big change of place (into the club, into the air, a storm) fades
the cue out and the next fitting one comes after a breath. Cues aren't repeated within the last four; a mood without a
fresh cue borrows from its neighbours (`MoodFallbacks`). A cue never starts under a voice line (it waits for the words
to end). The mood changes only after the moment has asked for it for 3 s
(a step through a door and back cuts nothing); a cabin, a carriage or a kiosk with the open sky all round keeps the
outdoor moods (`GetOpenSky` over 0.75). A record, a radio, the ship's band, Topi's place, the spaceflight and a
festival's tune within 100 m (`ULyudFestivalSubsystem::HoldAmbientMusic`) hold the music off (`SetMusicHold`); when the
last lets go it comes back after 12 s of quiet. Under water it is low-passed (650 Hz) and 6 dB lower.

## Wind for anything else: `ULyudWindAudioComponent` (`Public/Audio/LyudWindAudio.h`)

The same wind voice as a component: `SetWind(WindSpeed, Gustiness, YawToWindDeg, AirSpeed)` every frame. The bird's
flight uses it for the wind round its head (airspeed rush and buffeting).

## Console

`lyud.Sound 0` silence (A/B), `lyud.Sound.Bed 0` no procedural bed, `lyud.Music 0`, `lyud.Music.Next`,
`lyud.Music.Mood <name>`, `lyud.Music.Gap <scale>`, `lyud.Sound.Debug 1`, `lyud.Sound.Steps 0` no footsteps,
`lyud.Sound.Reverb 0` no rooms' reverb, `lyud.Sound.PoolLoad 0|1|2` how the pools load ("Loading"),
`lyud.Sound.Umbrella 0..1`, `lyud.Sound.Windows 0..1`, `lyud.Sound.Force "Hail=0.8 Melt=1 Glaze=1 Drip=1 IceRate=-1.5
Puddles=1 FogSignal=1"` (tests: forces those inputs). Weather: `lyud.Weather.*`
(docs/sea_and_wind.md, "Clouds and rain").

## Making and checking

- `python3 tools/city/silent_sounds_audit.py` lists every sound id the game names and whether it plays; what is still
  silent, and the stand-ins the town's `sound_alias` uses meanwhile: docs/sound_backlog.md. The ids the C++ names have
  their own stand-ins, `Content/City/sound_alias.json` (`ULyudSoundscapeSubsystem::Pick` and `LoadOrStandIn`, read once).
- `python3 tools/audio_levels.py` (numpy; reads the wavs through git-lfs, `git lfs fetch -I 'audio/sfx/**'`) measures
  every committed effect: peak, RMS, integrated loudness per take, pool and group, the outliers and the loops' seams;
  `--write-gains` rewrites `Content/City/sound_gain.json`.
- `tools/audiosim/run.sh day [place [day]]` plays whole days through the game's own rules of the day
  (`Private/Audio/SoundscapeDay.h`) and the bed: five places (the club's cliff, the promenade, a town street, the pier's
  head, the forest's edge over the club) on seven of the weather engine's own days (a clear summer and winter day, a
  windy and a rainy autumn day, a summer thunderstorm, a foggy and a snowy day), each layer's level every half hour, the
  town's murmur, the far one-shots' rates, the stereo balance, old rules beside new; `Saved/AudioSim/day.csv`.
  `run.sh walk`: the surf from the cliff top down the stair to the water, metre by metre. `run.sh outdoor [place]`: the
  promenade, the town's beach, the pier, the market, the Aton coast (its plank bridge, boardwalk, brook mouth, belvedere)
  and the upland wood at 9, 13, 20 and 0:30 h on six kinds of day, the hero walking: the bed and its loudest layer, the
  murmur, the crickets, the crowds, what the steps sound on and how far over the bed, the music's mood.
- `tools/audiosim/run.sh map [--rev REV]` (`map_ear.py`) walks every room on the map by its data: what plays there by day,
  at night, in the rain and shut, and which rooms are silent, a short loop alone, alike, or start shared loops in step;
  `--rev HEAD` for before. `run.sh north`: the North's places, the cone's grumble and the valley's vents.
- `tools/audiosim/run.sh test` builds the DSP with clang and checks it in seconds (levels, silence, monotony,
  thunder delay, muffling); `run.sh render [scene]` writes `Saved/AudioSim/<scene>.wav`;
  `tools/audiosim/spectrogram.py <wav>` (Blender's python, numpy) draws a spectrogram PNG. Tune the voices there.
- `tools/gen_sounds.py --list | --sfx | --music [ids]` (FAL_API_KEY; Blender's python) generates what
  `audio/sounds.json` asks for and rewrites `audio/SOURCES.md`. Costs: ElevenLabs SFX $0.002/s, Stable Audio $0.20 a cue.
- `UnrealEditor-Cmd <uproject> -run=pythonscript -script=unreal/scripts/import_audio.py` imports them.
- `tools/audiosim/run.sh render drizzle_then_rain umbrella hail_roof blizzard snow_hush fog_lighthouse thaw
  glaze_twigs sea_ice_night ice_floes footsteps thunder_approach ...` renders the weather voices; `run.sh test` checks them.
- `unreal/scripts/test_weather_sound.sh` (WSOUNDTEST_ONLY=a,b) records the weather presets in the game to
  `Saved/WeatherSound/*.wav`, walking for the footsteps.
- `unreal/scripts/test_audio.sh` records the game's own mix at spots and weathers to `Saved/AudioTest/*.wav`
  offscreen and silently (`au.LinearGainScalarForFinalOutut=0` mutes the speakers after the recorded mix).
